#ifndef WOW_SOURCE_DEVREMOTEWORLD_H
#define WOW_SOURCE_DEVREMOTEWORLD_H

#include <string>

// Dev remote only: object state Lua can't see. Both return one JSON line, or "error: ..." outside the world.

// which is "player" (or empty) or "target".
std::string DevRemoteDescribeUnit(const std::string& which);

// Visible world objects within radius yards of the player, nearest first. types is a comma separated subset of
// unit,player,gameobject,dynamicobject,corpse, or "*" for all.
std::string DevRemoteListObjects(float radius, const std::string& types);

#endif
