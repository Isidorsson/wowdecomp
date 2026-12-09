// SPDX-License-Identifier: GPL-3.0-or-later
// The edge fade drawn: a converted retail model's edge-fade batches (M2EdgeFade.h) fade toward their silhouette.
// When a skin loads, the stock effect of each batch its file gives a fade is swapped for one of ours: the stock pixel
// program after Programs/EdgeFadeVertex.hlsl, which stands in for the stock Diffuse_T1, Diffuse_T1_T2 or Diffuse_Env
// and scales the vertex colour by the fade. One such effect is made for each stock effect and fade, so a batch's fade
// is found from its effect when it draws; merged geometry keeps batches of different fades apart.
// Needs a device that runs vs_3_0 and ps_3_0 programs; a batch whose programs cannot be made keeps its stock effect.
//
// The CVar modelEdgeFade (M2EdgeFadeRule::Mode): 0 off, 1 on, 2 only the batches with an EDGF record of their own.
// Models loaded while it is 0 keep their stock effects; otherwise turning it off stops the fade at the next draw.

#ifndef ENGINE_SOURCE_MODEL2_M2EDGEFADEDRAW_H
#define ENGINE_SOURCE_MODEL2_M2EDGEFADEDRAW_H

#include <cstdint>

class CM2SceneRender;
class CM2Shared;
class CShaderEffect;

namespace M2EdgeFadeDraw {

// After CM2Shared::InitializeSkinProfile set the effects of the skin of view (the skin profile it loaded).
void SubstituteEffects(CM2Shared* shared, uint32_t view);

// Whether the effect is an edge-fade one of ours.
bool Fades(const CShaderEffect* effect);

// Whether two batches drawn with these effects may be merged into one draw: the same edge fade, or none.
bool SameFade(const CShaderEffect* a, const CShaderEffect* b);

// Before a model batch's draw in CM2SceneRender, after its effect is current: the fade's registers, for our effects.
void SetRows(const CM2SceneRender* render);

// Out-of-range values turn it off.
void SetMode(int32_t mode);

}

#endif
