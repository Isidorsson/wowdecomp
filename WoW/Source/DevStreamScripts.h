#ifndef WOW_SOURCE_DEVSTREAMSCRIPTS_H
#define WOW_SOURCE_DEVSTREAMSCRIPTS_H

#include <string>
#include <vector>

// The server's script folder (devStreamScripts), so saving a server Lua file reaches the server: the interface's
// DevStream_OnServerScripts (AIO) asks it to send the client files again or reload Eluna.

void DevStreamScriptsInitialize();

// The folder with a trailing backslash, or empty when devStreamScripts is unset or names no folder.
std::string DevStreamScriptsRoot();

// Whether a change at relative (under the folder) is a script the server loads.
bool DevStreamIsServerScript(const std::string& relative);

// Hands the saved scripts to the interface and says what became of them.
std::string DevStreamSendServerScripts(const std::vector<std::string>& relatives);

#endif
