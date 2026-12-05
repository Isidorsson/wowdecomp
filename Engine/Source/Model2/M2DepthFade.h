// SPDX-License-Identifier: GPL-3.0-or-later
// The depth fade spike: retail fades blended model batches where they near the world behind them
// (wxl-modern-m2 render/DepthFade.cpp, dev d63e6d52). This first step only proves the Vulkan device gives a program
// the scene's depth: with the CVar modelDepthFade at 2, CM2SceneRender::DrawBatch draws blended batches with
// Programs/DepthDebugPixel.hlsl: the scene's depth red nearer than 15 yards, green to 40, blue beyond, white where
// nothing was drawn. The fade itself is not built.

#ifndef ENGINE_SOURCE_MODEL2_M2DEPTHFADE_H
#define ENGINE_SOURCE_MODEL2_M2DEPTHFADE_H

#include <cstdint>

class M2Material;

namespace M2DepthFade {

// After CShaderEffect::SetShaders: the batch's pixel program swapped for the depth debug's when the mode asks.
void Override(const M2Material* material);

// Out-of-range values are clamped.
void SetMode(int32_t mode);

}

#endif
