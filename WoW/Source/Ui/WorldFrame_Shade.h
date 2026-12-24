#ifndef WOW_SOURCE_UI_WORLDFRAME_SHADE_H
#define WOW_SOURCE_UI_WORLDFRAME_SHADE_H

// Not in the original: soft shading in corners, under things and where they touch the ground (ambient occlusion), by the
// Vulkan renderer (wxl_gx_vk_backend::world_shade). It works with any look of the world (WorldFrame_Look.h) and without.
//
//   worldShade          0 or 1
//   worldShadeStrength  0 to 1     how dark it gets
//   worldShadeReach     0.5 to 4   how far a thing's shading goes, in yards

// Registers the CVars (from ClientRegisterConsoleCommands). They are read each frame: a change shows at once.
void WorldShadeRegisterCVars();

// In CGWorldFrame::OnWorldRender once the solid world is drawn, with its view, projection and viewport still set.
void WorldShadeDraw();

#endif
