#include "DevRemote.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include <windows.h>
#include <sddl.h>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "Engine/Source/ConsoleBase/IConsole.h"
#include "Engine/Source/Event/Event.h"
#include "Engine/Source/Frame/CSimpleTop.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/Os/TimeManager.h"
#include "Engine/Source/lua-5.1/src/lauxlib.h"
#include "Engine/Source/lua-5.1/src/lua.h"
#include "WoW/Source/DevRemoteJson.h"
#include "WoW/Source/DevRemoteLog.h"
#include "WoW/Source/DevRemoteWorld.h"
#include "WoW/Source/DevStream.h"

// One pipe per client process so wowctl can drive several clients at once.
static const char* const PIPE_PREFIX = "\\\\.\\pipe\\wowdecomp-dev-";
static const DWORD PIPE_BUFFER_SIZE = 64 * 1024;

// One request in flight at a time: the pipe thread parks it here and the main thread answers it on a later poll.
static std::mutex s_lock;
static std::condition_variable s_answered;
static std::string s_request;
static std::string s_response;
static bool s_pending;

struct LuaValue {
    int32_t type;
    std::string text;
};

struct LuaResult {
    std::vector<std::string> prints;
    std::vector<LuaValue> values;
    std::string error;
};

struct LuaJob {
    const std::string* code;
    LuaResult result;
};

// A wait parks the request and re-runs its condition every poll until it is truthy or the time runs out.
struct WaitJob {
    bool active;
    std::string code;
    uint32_t started;
    uint32_t timeoutMs;
};

static WaitJob s_wait;

static int32_t CollectPrint(lua_State* L) {
    std::string line;
    int32_t count = lua_gettop(L);

    for (int32_t i = 1; i <= count; i++) {
        lua_getglobal(L, "tostring");
        lua_pushvalue(L, i);
        lua_call(L, 1, 1);

        if (i > 1) {
            line += '\t';
        }

        const char* text = lua_tostring(L, -1);
        line += text ? text : "?";
        lua_pop(L, 1);
    }

    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushstring(L, line.c_str());
    lua_rawseti(L, -2, static_cast<int32_t>(lua_objlen(L, -2)) + 1);
    lua_pop(L, 1);
    return 0;
}

static void CollectResults(lua_State* L, int32_t first, int32_t printed, LuaResult& result) {
    size_t lines = lua_objlen(L, printed);

    for (size_t i = 1; i <= lines; i++) {
        lua_rawgeti(L, printed, static_cast<int32_t>(i));
        result.prints.push_back(lua_tostring(L, -1));
        lua_pop(L, 1);
    }

    for (int32_t i = first; i <= lua_gettop(L); i++) {
        int32_t type = lua_type(L, i);
        lua_getglobal(L, "tostring");
        lua_pushvalue(L, i);
        lua_call(L, 1, 1);
        const char* text = lua_tostring(L, -1);
        result.values.push_back({ type, text ? text : "?" });
        lua_pop(L, 1);
    }
}

// Runs under lua_cpcall so an error anywhere, even in a __tostring while collecting, comes back as text.
static int32_t RunLuaProtected(lua_State* L) {
    LuaJob* job = static_cast<LuaJob*>(lua_touserdata(L, 1));
    const std::string& code = *job->code;
    lua_settop(L, 0);
    lua_newtable(L);
    const int32_t printed = 1;
    lua_pushvalue(L, printed);
    lua_pushcclosure(L, CollectPrint, 1);
    lua_setglobal(L, "print");

    std::string expression = "return " + code;
    int32_t status = luaL_loadbuffer(L, expression.c_str(), expression.size(), "=wowctl");

    if (status) {
        lua_pop(L, 1);
        status = luaL_loadbuffer(L, code.c_str(), code.size(), "=wowctl");
    }

    if (!status) {
        status = lua_pcall(L, 0, LUA_MULTRET, 0);
    }

    if (status) {
        const char* message = lua_tostring(L, -1);
        job->result.error = message ? message : "unknown";
        lua_settop(L, printed);
    }

    CollectResults(L, printed + 1, printed, job->result);
    return 0;
}

// Runs like a REPL: tries the code as an expression first so `wowctl lua UnitName("player")` returns a value,
// and swaps in a print that collects into the response instead of the chat frame.
static LuaResult RunLua(const std::string& code) {
    lua_State* L = FrameScript_GetContext();
    LuaJob job = { &code, {} };

    if (!L) {
        job.result.error = "Lua is not initialized yet";
        return job.result;
    }

    int32_t top = lua_gettop(L);
    lua_getglobal(L, "print");

    if (lua_cpcall(L, RunLuaProtected, &job)) {
        const char* message = lua_tostring(L, -1);
        job.result.error = message ? message : "unknown";
    }

    lua_pushvalue(L, top + 1);
    lua_setglobal(L, "print");
    lua_settop(L, top);
    return job.result;
}

static bool IsTruthy(const LuaResult& result) {
    if (!result.error.empty() || result.values.empty()) {
        return false;
    }

    const LuaValue& first = result.values[0];
    return first.type != LUA_TNIL && !(first.type == LUA_TBOOLEAN && first.text == "false");
}

static void AppendJsonValue(std::string& out, const LuaValue& value) {
    bool finite = value.text.find_first_of("ni") == std::string::npos;

    if (value.type == LUA_TNIL) {
        out += "null";
    } else if (value.type == LUA_TBOOLEAN || (value.type == LUA_TNUMBER && finite)) {
        out += value.text;
    } else {
        DevRemoteJsonString(out, value.text.c_str());
    }
}

static std::string FormatJson(const LuaResult& result, const std::string& extra) {
    std::string out = "{\"prints\":[";

    for (size_t i = 0; i < result.prints.size(); i++) {
        out += i ? "," : "";
        DevRemoteJsonString(out, result.prints[i].c_str());
    }

    out += "],\"values\":[";

    for (size_t i = 0; i < result.values.size(); i++) {
        out += i ? "," : "";
        AppendJsonValue(out, result.values[i]);
    }

    out += "]";

    if (!result.error.empty()) {
        out += ",\"error\":";
        DevRemoteJsonString(out, result.error.c_str());
    }

    return out + extra + "}\n";
}

// Returns true once the wait is answered, false to look again on the next poll.
static bool StepWait(std::string& response) {
    LuaResult result = RunLua(s_wait.code);
    uint32_t waited = OsGetAsyncTimeMs() - s_wait.started;
    bool timedOut = waited >= s_wait.timeoutMs;

    if (result.error.empty() && !IsTruthy(result) && !timedOut) {
        return false;
    }

    if (result.error.empty() && !IsTruthy(result)) {
        result.error = "timeout after " + std::to_string(s_wait.timeoutMs) + " ms";
    }

    response = FormatJson(result, ",\"waitedMs\":" + std::to_string(waited));
    s_wait.active = false;
    return true;
}

// "<number> <rest>" with the number parsed and the rest left as it is.
static uint64_t SplitNumber(const std::string& payload, std::string& rest) {
    size_t space = payload.find(' ');
    rest = space == std::string::npos ? "" : payload.substr(space + 1);
    return strtoull(payload.c_str(), nullptr, 10);
}

// Returns false only when it started a wait, which a later poll answers.
static bool Dispatch(const std::string& request, std::string& response) {
    size_t space = request.find(' ');
    std::string command = request.substr(0, space);
    std::string payload = space == std::string::npos ? "" : request.substr(space + 1);
    std::string rest;

    if (command == "lua") {
        response = FormatJson(RunLua(payload), "");
    } else if (command == "wait") {
        uint32_t timeoutMs = static_cast<uint32_t>(SplitNumber(payload, rest));
        s_wait = { true, rest, OsGetAsyncTimeMs(), timeoutMs };
        return false;
    } else if (command == "console") {
        ConsoleCommandExecute(payload.c_str(), 0);
        response = "ok\n";
    } else if (command == "ping") {
        response = "pong\n";
    } else if (command == "state") {
        response = DevRemoteDescribeUnit(payload);
    } else if (command == "log") {
        uint64_t since = SplitNumber(payload, rest);
        response = DevRemoteLogRead(since, rest);
    } else if (command == "objects") {
        float radius = static_cast<float>(SplitNumber(payload, rest));
        response = DevRemoteListObjects(radius, rest);
    } else if (command == "stream") {
        response = DevStreamCommand(payload);
    } else {
        response = "error: unknown command '" + command + "' (expected lua, wait, console, state, objects, log, stream or ping)\n";
    }

    return true;
}

static int32_t DevRemotePoll(const void* data, void* param) {
    std::lock_guard<std::mutex> guard(s_lock);

    if (!s_pending) {
        return 1;
    }

    // A remote command is user activity. s_eventTime only moves on real input and starts at 0, so a client
    // driven purely over the pipe looks idle for the whole system uptime and the idle check logs it out on
    // entering the world.
    CSimpleTop::s_eventTime = OsGetAsyncTimeMs();

    bool answered = s_wait.active ? StepWait(s_response) : Dispatch(s_request, s_response) || StepWait(s_response);

    if (answered) {
        s_pending = false;
        s_answered.notify_one();
    }

    return 1;
}

static bool ReadRequest(HANDLE pipe, std::string& request) {
    char buffer[4096];
    request.clear();

    for (;;) {
        DWORD read = 0;
        BOOL ok = ReadFile(pipe, buffer, sizeof(buffer), &read, nullptr);
        request.append(buffer, read);

        if (ok) {
            return true;
        }

        if (GetLastError() != ERROR_MORE_DATA) {
            return false;
        }
    }
}

static void ServePipe() {
    // The default DACL only admits the creating token, so tools running sandboxed or at another integrity level get
    // access denied. Allow local read/write with a low integrity label; PIPE_REJECT_REMOTE_CLIENTS still keeps it local.
    PSECURITY_DESCRIPTOR descriptor = nullptr;

    if (!ConvertStringSecurityDescriptorToSecurityDescriptorA("D:(A;;GRGW;;;WD)S:(ML;;NW;;;LW)", SDDL_REVISION_1, &descriptor, nullptr)) {
        return;
    }

    SECURITY_ATTRIBUTES attributes = { sizeof(attributes), descriptor, FALSE };
    std::string name = PIPE_PREFIX + std::to_string(GetCurrentProcessId());

    for (;;) {
        HANDLE pipe = CreateNamedPipeA(name.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, PIPE_BUFFER_SIZE, PIPE_BUFFER_SIZE, 0, &attributes);

        if (pipe == INVALID_HANDLE_VALUE) {
            return;
        }

        if (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED) {
            std::string request;

            if (ReadRequest(pipe, request)) {
                std::unique_lock<std::mutex> guard(s_lock);
                s_request = request;
                s_pending = true;
                s_answered.wait(guard, [] { return !s_pending; });
                std::string response = s_response;
                guard.unlock();

                DWORD written = 0;
                WriteFile(pipe, response.data(), static_cast<DWORD>(response.size()), &written, nullptr);
                FlushFileBuffers(pipe);
            }
        }

        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}

void DevRemoteInitialize() {
    DevRemoteLogInitialize();
    EventRegister(EVENT_ID_POLL, DevRemotePoll);
    DevStreamInitialize();
    std::thread(ServePipe).detach();
}

#else

void DevRemoteInitialize() {
}

#endif
