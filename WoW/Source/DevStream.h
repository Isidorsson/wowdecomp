#ifndef WOW_SOURCE_DEVSTREAM_H
#define WOW_SOURCE_DEVSTREAM_H

#include <string>

// Local development aid, not part of the original client; built with WOWDECOMP_DEV_REMOTE. Content streaming: every
// folder archive the client has open (any patch-?.MPQ folder, found in its archive list) and the loose Interface folder
// are watched, and a changed file is read again while the client runs:
//
//   .blp                      textures read again in place
//   .m2 .mdx .skin            dropped from the model cache; units, game objects and doodads in view made again
//   .lua .xml .toc            ReloadUI (the glue screens outside the world)
//   DBFilesClient\*.dbc       the table read again (DB/DBClient/DBClientReload.h)
//   .adt .wmo .wdt            the map around the player loaded again; a new WDT's tiles too
//
// A new patch-?.MPQ folder (or packed archive) dropped into Data\ is opened at the priority its name gives it, and its
// files are taken as changed. Changes are batched: a file is handled once it has been quiet for a moment and can be
// opened without anyone writing it. Commands come over the dev pipe ("stream ...", see DevStreamCommand) and from Lua
// (DevStreamReload, DevStreamRefresh, DevStreamStatus); a Lua function DevStream_OnReload(kind, name, message), if an
// addon defines one, is called for each file handled.
void DevStreamInitialize();

// status | on | off | chat on|off | reload <client path> | world | ui | rescan | refresh <cache> [id]
std::string DevStreamCommand(const std::string& payload);

#endif
