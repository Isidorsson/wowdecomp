// SPDX-License-Identifier: GPL-3.0-or-later
// The depth fade: retail fades blended model batches where they near the world behind them, so a spell's glow or a
// waterfall's mist meets the ground softly instead of cutting into it (seen in wxl-modern-m2 render/DepthFade.cpp,
// dev d63e6d52; written fresh). On the Vulkan device only, which gives a pixel program the scene's depth: around each
// batch M2DepthFadeRule::Fades lets fade, the device draws its pixel program's depth fade variant (wxl_gx_vk_backend's
// depth_fade), its colour after the program by how far the depth behind it lies, with the rows M2DepthFadeRule makes.
//
// The CVars: modelDepthFade (0 off, 1 the fade, 2 blended batches draw the scene's depth instead: red nearer than
// 15 yards, green to 40, blue beyond, white where nothing was drawn, Programs/DepthDebugPixel.hlsl),
// modelDepthFadeScale (one over the yards a batch fades over), modelDepthFadeExponent and modelDepthFadeModels
// (M2DepthFadeRule::Models).

#ifndef ENGINE_SOURCE_MODEL2_M2DEPTHFADE_H
#define ENGINE_SOURCE_MODEL2_M2DEPTHFADE_H

#include <cstdint>

class CM2Scene;
class CM2SceneRender;

namespace M2DepthFade {

// Before a model batch's, ribbon's or particles' draw in CM2SceneRender, after their shader effect is set: the fade
// set, or their pixel program swapped for the depth debug's. True when End must follow the draw. A batch laid on the
// ground (M2GroundConform.h) is @p conformed and does not fade.
bool Begin(const CM2SceneRender* render, bool conformed = false);

// After the draw: the fade cleared.
void End();

// Out-of-range values are clamped.
void SetMode(int32_t mode);
void SetScale(float scale);
void SetExponent(float exponent);
void SetModels(int32_t models);

// The world's scene (World::s_m2Scene), whose models fade; null when there is none.
void SetWorldScene(const CM2Scene* scene);

}

#endif
