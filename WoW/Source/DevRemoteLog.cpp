#include "DevRemoteLog.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include <cstring>
#include <deque>
#include <mutex>
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/Os/TimeManager.h"
#include "WoW/Source/DevRemoteJson.h"

static const size_t LOG_CAPACITY = 2000;
static const size_t LOG_TEXT_LIMIT = 4000;
static const size_t LOG_READ_LIMIT = 500;

struct LogEntry {
    uint64_t seq;
    uint32_t timeMs;
    const char* kind;
    std::string text;
};

// Console lines can come from other threads, so the ring has its own lock rather than relying on the main thread.
static std::mutex s_logLock;
static std::deque<LogEntry> s_log;
static uint64_t s_nextSeq = 1;

void DevRemoteLogAppend(const char* kind, const char* text) {
    if (!text || !*text) {
        return;
    }

    std::string clipped(text, strnlen(text, LOG_TEXT_LIMIT));
    std::lock_guard<std::mutex> guard(s_logLock);
    s_log.push_back({ s_nextSeq++, static_cast<uint32_t>(OsGetAsyncTimeMs()), kind, std::move(clipped) });

    if (s_log.size() > LOG_CAPACITY) {
        s_log.pop_front();
    }
}

static bool KindListed(const std::string& kinds, const char* kind) {
    if (kinds.empty() || kinds == "*") {
        return true;
    }

    std::string padded = "," + kinds + ",";
    return padded.find("," + std::string(kind) + ",") != std::string::npos;
}

std::string DevRemoteLogRead(uint64_t since, const std::string& kinds) {
    std::lock_guard<std::mutex> guard(s_logLock);
    uint64_t oldest = s_log.empty() ? s_nextSeq : s_log.front().seq;
    uint64_t dropped = since < oldest && since > 0 ? oldest - since : 0;
    uint64_t next = s_nextSeq;
    size_t written = 0;
    std::string entries;

    for (const LogEntry& entry : s_log) {
        if (entry.seq < since || !KindListed(kinds, entry.kind)) {
            continue;
        }

        if (written == LOG_READ_LIMIT) {
            next = entry.seq;
            break;
        }

        char head[96];
        snprintf(head, sizeof(head), "%s{\"seq\":%llu,\"t\":%u,\"kind\":\"%s\",\"text\":", written ? "," : "", static_cast<unsigned long long>(entry.seq), entry.timeMs, entry.kind);
        entries += head;
        DevRemoteJsonString(entries, entry.text.c_str());
        entries += '}';
        written++;
    }

    char head[96];
    snprintf(head, sizeof(head), "{\"next\":%llu,\"dropped\":%llu,\"entries\":[", static_cast<unsigned long long>(next), static_cast<unsigned long long>(dropped));
    return head + entries + "]}\n";
}

static void LogLuaError(const char* message) {
    DevRemoteLogAppend("lua", message);
}

// Only string arguments are read: lua_tostring on a number converts it in place and handlers would see a string.
static const char* StringArg(lua_State* L, int32_t index) {
    return lua_type(L, index) == LUA_TSTRING ? lua_tostring(L, index) : "";
}

static void LogEvent(const char* event, lua_State* L, int32_t argCount) {
    const char* kind = nullptr;

    if (!strncmp(event, "CHAT_MSG_", 9) && strcmp(event, "CHAT_MSG_ADDON")) {
        kind = "chat";
    } else if (!strcmp(event, "UI_ERROR_MESSAGE") || !strcmp(event, "UI_INFO_MESSAGE")) {
        kind = "ui";
    }

    if (!kind || argCount < 1) {
        return;
    }

    // Callers push the event name first, then its arguments.
    int32_t first = lua_gettop(L) - argCount + 1;

    if (!strcmp(StringArg(L, first), event)) {
        first++;
    }

    const char* message = first <= lua_gettop(L) ? StringArg(L, first) : "";
    const char* sender = first + 1 <= lua_gettop(L) ? StringArg(L, first + 1) : "";
    std::string text = event;

    if (*sender) {
        text += " [";
        text += sender;
        text += "]";
    }

    text += ": ";
    text += message;
    DevRemoteLogAppend(kind, text.c_str());
}

void DevRemoteLogInitialize() {
    FrameScript_ErrorObserver = LogLuaError;
    FrameScript_EventObserver = LogEvent;
}

#else

void DevRemoteLogInitialize() {
}

void DevRemoteLogAppend(const char* kind, const char* text) {
}

std::string DevRemoteLogRead(uint64_t since, const std::string& kinds) {
    return "";
}

#endif
