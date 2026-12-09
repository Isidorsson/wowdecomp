#include "DevStreamScripts.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include <windows.h>
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/Types.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/lua-5.1/src/lua.h"
#include "WoW/Source/DevStreamPath.h"

// Folders under the script folder the server never loads from, written by tools and version control.
static const char* const SKIPPED_FOLDERS[] = { ".git\\", "node_modules\\", "tools\\" };

static CVar* s_scriptsCVar;

void DevStreamScriptsInitialize() {
    s_scriptsCVar = CVar::Register("devStreamScripts", "The server's Lua script folder, so saving a script there reaches the server", CVAR_FLAGS::CVAR_ARCHIVE, "", nullptr, CATEGORY_DEBUG, false, nullptr, false);
}

std::string DevStreamScriptsRoot() {
    const char* value = s_scriptsCVar && s_scriptsCVar->m_stringValue.m_str ? s_scriptsCVar->m_stringValue.m_str : "";
    std::string root = DevStreamBackslashed(value);

    if (root.empty()) {
        return root;
    }

    DWORD attributes = GetFileAttributesA(root.c_str());

    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        return "";
    }

    return root.back() == '\\' ? root : root + "\\";
}

bool DevStreamIsServerScript(const std::string& relative) {
    std::string path = DevStreamLower(DevStreamBackslashed(relative));
    std::string extension = DevStreamExtension(path);

    if (extension != "lua" && extension != "ext") {
        return false;
    }

    for (const char* folder : SKIPPED_FOLDERS) {
        if (path.rfind(folder, 0) == 0 || path.find(std::string("\\") + folder) != std::string::npos) {
            return false;
        }
    }

    return true;
}

std::string DevStreamSendServerScripts(const std::vector<std::string>& relatives) {
    lua_State* L = FrameScript_GetContext();

    if (!L) {
        return "no interface to send them to";
    }

    int32_t top = lua_gettop(L);
    lua_getglobal(L, "DevStream_OnServerScripts");

    if (!lua_isfunction(L, -1)) {
        lua_settop(L, top);
        return "the interface has no DevStream_OnServerScripts (AIO) to send them to the server";
    }

    lua_createtable(L, static_cast<int32_t>(relatives.size()), 0);

    for (size_t i = 0; i < relatives.size(); i++) {
        std::string path = relatives[i];

        for (char& c : path) {
            c = c == '\\' ? '/' : c;
        }

        lua_pushstring(L, path.c_str());
        lua_rawseti(L, -2, static_cast<int32_t>(i + 1));
    }

    std::string message = "sent to the server";

    if (lua_pcall(L, 1, 0, 0) != 0) {
        const char* error = lua_tostring(L, -1);
        message = std::string("DevStream_OnServerScripts failed: ") + (error ? error : "no message");
    }

    lua_settop(L, top);
    return message;
}

#else

void DevStreamScriptsInitialize() {
}

std::string DevStreamScriptsRoot() {
    return "";
}

bool DevStreamIsServerScript(const std::string& relative) {
    return false;
}

std::string DevStreamSendServerScripts(const std::vector<std::string>& relatives) {
    return "";
}

#endif
