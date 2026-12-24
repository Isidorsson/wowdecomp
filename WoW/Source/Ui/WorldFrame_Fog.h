#ifndef WOW_SOURCE_UI_WORLDFRAME_FOG_H
#define WOW_SOURCE_UI_WORLDFRAME_FOG_H

class C3Vector;

// Not in the original: fog that lies in the world, with light beams and lamps glowing in it, by the Vulkan renderer
// (wxl_gx_vk_backend::world_fog). It adds to the game's own distance fog and takes its colours from it.
//
//   worldFog         0 or 1
//   worldFogDensity  0 to 1   the fog that fills the air
//   worldFogGround   0 to 1   the mist on low ground
//   worldFogBeams    0 to 1   how strongly the sun and moon light it
//   worldFogLamps    0 or 1   lamps and fires light it
//   worldFogQuality  0 to 2

// Registers the CVars (from ClientRegisterConsoleCommands). They are read each frame: a change shows at once.
void WorldFogRegisterCVars();

// Whether there may be fog this frame. The water has to write its depth then, or it would get the fog of its bed.
bool WorldFogIsOn();

// In CGWorldFrame::OnWorldRender with the camera above water, once the solid world, the grass and the water are drawn,
// with its view, projection and viewport still set.
void WorldFogDraw(const C3Vector& camera);

#endif
