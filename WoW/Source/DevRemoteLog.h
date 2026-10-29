#ifndef WOW_SOURCE_DEVREMOTELOG_H
#define WOW_SOURCE_DEVREMOTELOG_H

#include <cstdint>
#include <string>

// Dev remote only: a ring of what the player would otherwise have to read off the screen (Lua errors, console lines,
// chat and UI messages), so `wowctl log` can show what happened since its last call. Survives /reload.
void DevRemoteLogInitialize();
void DevRemoteLogAppend(const char* kind, const char* text);

// JSON {"next":N,"dropped":D,"entries":[...]} of entries with seq >= since whose kind is listed in kinds
// (comma separated, "*" for all). next is the seq to ask for on the following call.
std::string DevRemoteLogRead(uint64_t since, const std::string& kinds);

#endif
