#ifndef WOW_SOURCE_DEVREMOTE_H
#define WOW_SOURCE_DEVREMOTE_H

// Local development aid, not part of the original client: a named pipe (\\.\pipe\wowdecomp-dev-<pid>) that runs Lua,
// console commands, waits and state reads on the main thread so tools/wowctl can drive the client. Only built with
// WOWDECOMP_DEV_REMOTE. Requests are "<command> <payload>"; see tools/wowctl/README.md for the commands.
void DevRemoteInitialize();

#endif
