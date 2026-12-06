// SPDX-License-Identifier: GPL-3.0-or-later
// Ground conform, experimental and off unless the modelGroundConform CVar is set. Flat spell effects (rings, auras,
// target circles) are normally a single plane, so on uneven ground they sink into slopes and hover over hollows. This
// module projects such an effect onto the terrain instead. The idea follows wxl-modern-m2's render/GroundConform.hpp;
// the code is this project's own. It needs the scene depth on sampler 13, so only the Vulkan device takes part.
//
// CM2SceneRender::DrawBatch calls Begin and End around a batch that M2GroundConformRule::Conforms accepts:
//   Begin redirects the batch's ordinary draw (its own shaders, textures and animation) into a square offscreen
//   texture by swapping the projection constants c2-c5 for a top-down view that fits the model's bounds.
//   End restores the scene target and draws a volume around the effect with Programs/GroundConform*.hlsl. Each
//   pixel rebuilds the terrain point behind it from scene depth, maps it into the top-down view and samples the
//   offscreen texture there.
// Such a batch also skips the depth fade (M2DepthFadeRule::Batch::conformed).
//
// Tuning CVars: modelGroundConformFlatness, modelGroundConformReach, modelGroundConformResolution (see
// M2GroundConformRule for their ranges).

#ifndef ENGINE_SOURCE_MODEL2_M2GROUNDCONFORM_H
#define ENGINE_SOURCE_MODEL2_M2GROUNDCONFORM_H

#include <cstdint>

class CM2Scene;
class CM2SceneRender;

namespace M2GroundConform {

// Called from CM2SceneRender::DrawBatch once the batch's shaders are set. Returns true when the batch was redirected
// into the offscreen texture, in which case End must be called after the draw.
bool Begin(const CM2SceneRender* render);

// Restores the scene target, viewport and projection, then composites the offscreen texture onto the terrain.
void End();

void SetOn(bool on);
// Out-of-range values are clamped.
void SetFlatness(float flatness);
void SetReach(float reach);
void SetResolution(int32_t resolution);

// Only models of this scene (World::s_m2Scene) are considered; pass null when no world is loaded.
void SetWorldScene(const CM2Scene* scene);

}

#endif
