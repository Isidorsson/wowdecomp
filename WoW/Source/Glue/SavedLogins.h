#ifndef GLUE_SAVED_LOGINS_H
#define GLUE_SAVED_LOGINS_H

// Not in the original. This dev client remembers every account that logs in, with its password, in the hidden
// savedLogins CVar (plain hex in WTF\Config.wtf, not encrypted), and fills the login screen from it
// (SavedLogins.lua). Only a login the logon server accepts is saved. Dev builds only (WOWDECOMP_DEV_REMOTE): in
// any other build these do nothing.
namespace SavedLogins {

// The CVar and the glue functions GetSavedLogins, GetSavedLoginPassword and ForgetSavedLogin
void RegisterScriptFunctions();

// Runs SavedLogins.lua; call once the login screens' frames have loaded
void RunLoginScreenScript();

// CGlueMgr::LoginServerLogin, before it wipes the password
void OnLoginRequested(const char* accountName, const char* password);

// The logon server accepted the login last requested
void OnAuthenticated();

}

#endif
