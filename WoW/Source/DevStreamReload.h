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

// Drops the sound engine's cached copies of the sound file, so its next play reads the file. Returns how many; cached
// says how many sound files the cache holds.
uint32_t DevStreamDropSound(const std::string& name, uint32_t& cached);

// Whether the name is one of a model's files the model cache can be told about (a model, its skin or animation file).
bool DevStreamIsModelName(const std::string& name);

// Drops the model (or the model of a .skin) from the model cache so its next use reads the file; adds the dropped
// files to evicted for DevStreamRedrawObjects.
uint32_t DevStreamEvictModel(const std::string& name, std::vector<const void*>& evicted);

struct DevStreamRedraw {
    // Cached model files dropped by DevStreamEvictModel.
    std::vector<const void*> evicted;
    // Models (or their skins) that were not cached: an object whose file was missing draws a placeholder instead.
    std::vector<std::string> added;
    // Every unit and player in view, after a display table changed.
    bool everyUnit = false;

    bool Empty() const {
        return evicted.empty() && added.empty() && !everyUnit;
    }
};

// Units, players, their mounts and game objects in view that draw one of the evicted files or whose model is one of
// the added ones, made again; with everyUnit, every unit and player in view too. The active player is always looked
// at. Returns how many.
uint32_t DevStreamRedrawObjects(const DevStreamRedraw& redraw);

// Whether a doodad of the loaded map draws the missing-model placeholder. A doodad keeps no name of the file it wanted,
// so a new model may be the one it lacks, and only loading the map again can tell.
bool DevStreamPlaceholderDoodads();

// Ground clutter (grass and the like) that draws one of the evicted files lets go of its model, so the next map load
// makes it from the file. Returns how many.
uint32_t DevStreamDropClutterModels(const std::vector<const void*>& evicted);

// Every portrait drawn again from the unit's current model. The client keeps a creature's portrait per display and
// never draws it again on its own, so a remade unit would go on showing the old one.
void DevStreamRedrawPortraits();

// ReloadUI in the world, the glue screens reloaded outside it.
void DevStreamReloadInterface();

// Reads the current map's tile list again if name is its WDT, so new tiles load. False for any other file.
bool DevStreamReadAreaInfo(const std::string& name);

// Loads the map around the player again, as a teleport does: terrain, buildings and doodads. False outside the world.
bool DevStreamReloadWorld();

bool DevStreamInWorld();

#endif
