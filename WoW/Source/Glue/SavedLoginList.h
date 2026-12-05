#ifndef GLUE_SAVED_LOGIN_LIST_H
#define GLUE_SAVED_LOGIN_LIST_H

#include <cstddef>
#include <string>
#include <vector>

// Not in the original. The accounts this client logged in with, newest first, as one CVar value:
// HEX(NAME):HEX(password) entries joined by '|'. Hex keeps every password character away from Config.wtf's
// tokenizer, which splits a SET line on spaces, commas, semicolons and quotes. Pure: no CVar, no Lua.

struct SavedLogin {
    std::string name;  // upper case, as the logon server compares it
    std::string password;
};

using SavedLoginList = std::vector<SavedLogin>;

// Config.wtf lines are read into 2048 bytes; this leaves room for "SET savedLogins" and the quotes
constexpr std::size_t SAVED_LOGINS_MAX_VALUE = 2000;

std::string NormalizeLoginName(const std::string& name);

// Entries that are not well-formed hex pairs are skipped
SavedLoginList DecodeSavedLogins(const char* value);
std::string EncodeSavedLogins(const SavedLoginList& list);

// name (upper case) moved to the front holding password; the oldest entries dropped while the encoded list is
// longer than SAVED_LOGINS_MAX_VALUE. A blank name leaves the list as it is.
SavedLoginList RememberLogin(const SavedLoginList& list, const std::string& name, const std::string& password);
SavedLoginList ForgetLogin(const SavedLoginList& list, const std::string& name);
const SavedLogin* FindLogin(const SavedLoginList& list, const std::string& name);

#endif
