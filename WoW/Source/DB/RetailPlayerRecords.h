#ifndef WOW_SOURCE_DB_RETAILPLAYERRECORDS_H
#define WOW_SOURCE_DB_RETAILPLAYERRECORDS_H

#include <cstddef>
#include <cstdint>
#include "WoW/Source/DB/RetailNpcRecords.h"

struct CharacterPreferences;

// Not in the original. Players on retail bodies (RetailPlayerBody.h): with player_bodies=retail, the ChrRaces display
// of a race and sex it names draws the race's retail body, and the character component draws the player's composed
// skin as an NPC's bake.

// The served model row of the retail body a stock player display draws, false for any other display.
bool RetailPlayerBodyModel(int32_t displayId, int32_t& modelId);

// A guild tabard design as ApplyGuildColor takes it.
struct RetailGuildDesign {
    int32_t emblem;
    int32_t emblemColor;
    int32_t border;
    int32_t borderColor;
    int32_t background;
};

// What a player on a retail body wears on its skin: the item display ids of the slots that paint it
// (Retail::PLAYER_WORN_SLOTS of them, from the shirt) and its guild design; null for none.
struct RetailPlayerOutfit {
    const uint32_t* worn = nullptr;
    const RetailGuildDesign* guild = nullptr;
};

// The skin path ("Textures\BakedNpcTextures\retail-player-...") a character of these preferences draws on its retail
// body wearing outfit; false when its race and sex keep the installed body.
bool RetailPlayerSkinPath(const CharacterPreferences& preferences, const RetailPlayerOutfit& outfit, char* path, size_t size);

struct RetailPlayer {
    const CharacterPreferences* preferences = nullptr;
    RetailPlayerOutfit outfit;
};

// Reads the bodies and composes the skins of players that may be drawn soon on a worker, in order, leaving out those on
// installed bodies. No players: drops the bodies read ahead and not drawn, and the skins.
void PrepareRetailPlayers(const RetailPlayer* players, size_t count);

struct RetailPlayerBody {
    uint32_t race;
    uint32_t sex;
};

// PrepareRetailPlayers for characters whose look is not known yet: their bodies only.
void PrepareRetailBodies(const RetailPlayerBody* bodies, size_t count);

// The look a player's composed skin names (its meshes and its textures by type); false for any other skin.
bool FindRetailPlayerLook(const char* npcSkinTexture, RetailBodyLookView& look);

// Whether a skin path is a player's composed skin, which the component then dresses by the retail look.
bool IsRetailPlayerSkin(const char* npcSkinTexture);

// The 3.3.5 look values, as Retail::LookPart orders them.
enum RetailLookPart : uint32_t { RETAIL_LOOK_SKIN, RETAIL_LOOK_FACE, RETAIL_LOOK_HAIR_STYLE, RETAIL_LOOK_HAIR_COLOR, RETAIL_LOOK_FACIAL_HAIR, RETAIL_LOOK_PARTS };

#endif
