#ifndef ENGINE_SOURCE_RETAIL_RETAILPLAYERBODY_H
#define ENGINE_SOURCE_RETAIL_RETAILPLAYERBODY_H

#include <cstdint>
#include "Engine/Source/Retail/RetailConfig.h"
#include "Engine/Source/Retail/RetailDisplayChoice.h"

namespace Retail {

// Players on retail HD bodies (lua_scripts docs/WOWDECOMP-RETAIL-PLAYER-BODIES.md). A player's display (ChrRaces'
// male or female display) draws the race's converted retail body as an NPC body model row, and its skin is composed
// from the player's look (RetailPlayerSkin.h) and served under PlayerSkinName (RetailPath.h), which the character
// component draws as it draws an NPC's bake.

// Whether race and sex draw on the retail body: with player_bodies=retail, every classic race and sex
// (ClassicChrModel).
bool PlayerBodyIsRetail(PlayerBodies mode, uint32_t race, uint32_t sex);

// The stock player display drawn on the retail body: only the model changes, to bodyModelId (the body's served NPC
// body row, SyntheticNpcBodyModelId); the stock row's sounds, scale and the rest stay.
DisplayRow PlayerBodyDisplay(const DisplayRow& stock, int32_t bodyModelId);

}

#endif
