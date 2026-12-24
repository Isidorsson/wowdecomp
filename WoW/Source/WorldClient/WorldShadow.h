#ifndef WOW_SOURCE_WORLDCLIENT_WORLDSHADOW_H
#define WOW_SOURCE_WORLDCLIENT_WORLDSHADOW_H

#include <cstdint>

class CGxTex;

// Not in the original: the sun's and moon's real shadows over the whole world, by the Vulkan renderer. Units, trees,
// buildings and the terrain are drawn from the light's side into up to four square maps around the viewer, each wider and
// coarser than the one before (the rings). Once the solid world stands, a pass over the scene takes the sun's light away
// where a map says that something is in between (wxl_gx_vk_backend::world_shadow). The original's own shadow maps
// (ShadowCache.h), which only darken by a fixed 30 % and whose terrain casts none, stay off beside it, and so do the
// shadows painted on the terrain and the dark spot under units.
//
//   worldShadow          0 to 3   off, low, medium, high: the maps' size and reach, and how smooth the edges are
//   worldShadowStrength  0 to 1   how much of the sun's light a shadow takes
//   worldShadowDebug     0 to 2   1: green where the maps agree with the world, 2: the rings in colours

// Registers the CVars (from ClientRegisterConsoleCommands). They are read each frame: a change shows at once.
void WorldShadowRegisterCVars();

// Whether this frame has the shadows: then nothing else may draw shadows on the terrain or under units.
bool WorldShadowIsOn();

// In CShadowQuery::Update, before anything of the world is drawn: the rings that need it are drawn again. False when it is
// off, and the original's shadows have their turn.
bool WorldShadowUpdate();

// In CGWorldFrame::OnWorldRender once the solid world and its grass are drawn, with its view, projection and viewport
// still set.
void WorldShadowDraw();

// The maps as they stand this frame, nearest first. The rows' meaning is wxl_gx_vk_fog::ring_rows'.
struct WorldShadowRings {
    uint32_t count;
    CGxTex* tex[4];
    float rows[4][3][4];
};

// False: no maps this frame.
bool WorldShadowGetRings(WorldShadowRings& rings);

#endif
