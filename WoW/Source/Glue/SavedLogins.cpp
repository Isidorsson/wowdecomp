#include "WoW/Source/Glue/SavedLogins.h"

#include <string>
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/IConsole.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/lua-5.1/src/lauxlib.h"
#include "Engine/Source/lua-5.1/src/lua.h"
#include "WoW/Source/Client.h"
#include "WoW/Source/Glue/SavedLoginList.h"
#include "SavedLoginsLua.h"

// Dev clients only (built with WOWDECOMP_DEV_REMOTE, as DevBuild.bat does): a release build never stores passwords and
// keeps the stock login screen
#if defined(WOWDECOMP_DEV_REMOTE)
static constexpr bool SAVED_LOGINS_ENABLED = true;
#else
static constexpr bool SAVED_LOGINS_ENABLED = false;
#endif

static CVar* s_savedLoginsVar;

// The login last requested, kept until the logon server answers. The client wipes its own copy of the password once
// it is sent, and Lua shares one copy of equal strings, so the login screen cannot keep it.
static bool s_pending;
static std::string s_pendingName;
static std::string s_pendingPassword;

static SavedLoginList Load() {
    return DecodeSavedLogins(s_savedLoginsVar ? s_savedLoginsVar->m_stringValue.m_str : nullptr);
}

static void Store(const SavedLoginList& list) {
    s_savedLoginsVar->Set(EncodeSavedLogins(list).c_str(), true, false, false, true);
}

static void ClearPending() {
    s_pending = false;
    s_pendingName.clear();
    // Wiped as the client wipes its own copy
    s_pendingPassword.assign(s_pendingPassword.size(), '\0');
    s_pendingPassword.clear();
}

static const char* CheckName(lua_State* L, const char* usage) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: %s", usage);
        return nullptr;
    }
    return lua_tolstring(L, 1, nullptr);
}

// GetSavedLogins() -> name, ...: newest first
static int32_t Script_GetSavedLogins(lua_State* L) {
    SavedLoginList list = Load();
    luaL_checkstack(L, static_cast<int>(list.size()), "too many saved logins");
    for (const SavedLogin& entry : list) {
        lua_pushstring(L, entry.name.c_str());
    }
    return static_cast<int32_t>(list.size());
}

// GetSavedLoginPassword(name) -> password, or nil when the account is not saved
static int32_t Script_GetSavedLoginPassword(lua_State* L) {
    const char* name = CheckName(L, "GetSavedLoginPassword(\"accountName\")");
    SavedLoginList list = Load();
    const SavedLogin* entry = FindLogin(list, name);
    if (entry) {
        lua_pushlstring(L, entry->password.data(), entry->password.size());
    } else {
        lua_pushnil(L);
    }
    return 1;
}

// ForgetSavedLogin(name)
static int32_t Script_ForgetSavedLogin(lua_State* L) {
    const char* name = CheckName(L, "ForgetSavedLogin(\"accountName\")");
    Store(ForgetLogin(Load(), name));
    return 0;
}

void SavedLogins::RegisterScriptFunctions() {
    if (!SAVED_LOGINS_ENABLED) {
        return;
    }
    // Registered again each time the glue comes up; a registered CVar keeps its value
    s_savedLoginsVar = CVar::Register("savedLogins", "Accounts this client logged in with, newest first", CVAR_FLAGS::CVAR_HIDDEN, "", nullptr, CATEGORY_GAME, false, nullptr, false);

    FrameScript_RegisterFunction("GetSavedLogins", Script_GetSavedLogins);
    FrameScript_RegisterFunction("GetSavedLoginPassword", Script_GetSavedLoginPassword);
    FrameScript_RegisterFunction("ForgetSavedLogin", Script_ForgetSavedLogin);
}

void SavedLogins::RunLoginScreenScript() {
    if (!SAVED_LOGINS_ENABLED) {
        return;
    }
    FrameScript_Execute(SAVED_LOGINS_LUA, "SavedLogins.lua", nullptr);
}

void SavedLogins::OnLoginRequested(const char* accountName, const char* password) {
    ClearPending();
    if (!SAVED_LOGINS_ENABLED || !accountName || !*accountName || !password) {
        return;
    }
    s_pending = true;
    s_pendingName = accountName;
    s_pendingPassword = password;
}

void SavedLogins::OnAuthenticated() {
    if (!s_pending || !s_savedLoginsVar) {
        return;
    }
    Store(RememberLogin(Load(), s_pendingName, s_pendingPassword));
    // The login screen focuses the password box when an account name is saved
    g_accountNameVar->Set(NormalizeLoginName(s_pendingName).c_str(), true, false, false, true);
    ClearPending();
}
