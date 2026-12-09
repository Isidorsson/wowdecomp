#ifndef WOW_SOURCE_DEVSTREAMRELOAD_H
#define WOW_SOURCE_DEVSTREAMRELOAD_H

#include <cstdint>
#include <string>
#include <vector>

// Dev stream only: making the client read again what it already holds. Every call runs on the main thread. Names are
// client paths ("Creature\\Murloc\\Murloc.m2").

// Every texture loaded from name read again in place. busy counts ones still loading, atlas the ones packed into the
// interface's atlas (small square icons), which are not read again.
uint32_t DevStreamReloadTexture(const std::string& name, uint32_t& busy, uint32_t& atlas);

// Drops the model (or the model of a .skin) from the model cache so its next use reads the file; adds the dropped
// files to evicted for DevStreamRedrawObjects.
uint32_t DevStreamEvictModel(const std::string& name, std::vector<const void*>& evicted);

// Units, players and game objects in view drawn with one of the evicted files, made again; with everyUnit, every unit
// and player in view too (after a display table changed). The active player is always looked at. Returns how many.
uint32_t DevStreamRedrawObjects(const std::vector<const void*>& evicted, bool everyUnit);

// ReloadUI in the world, the glue screens reloaded outside it.
void DevStreamReloadInterface();

// Reads the current map's tile list again if name is its WDT, so new tiles load. False for any other file.
bool DevStreamReadAreaInfo(const std::string& name);

// Loads the map around the player again, as a teleport does: terrain, buildings and doodads. False outside the world.
bool DevStreamReloadWorld();

bool DevStreamInWorld();

#endif
