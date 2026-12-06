// SPDX-License-Identifier: GPL-3.0-or-later
// Not in the original: a fading model's particles of blend add (modern M2 blend 7, GxBlend_BlendAdd). The emitter puts
// the model's fade only in each vertex's alpha (CParticleEmitter2::m_alphaScale); blend add (One + InvSrcAlpha) adds
// the colour unscaled by that alpha, so the fade must scale the colour too or the glow stays whole. No client state,
// so the tests build it alone; CParticleEmitter2::BuildVertex applies it.

#ifndef ENGINE_SOURCE_SERVICES_PARTICLEFADE_H
#define ENGINE_SOURCE_SERVICES_PARTICLEFADE_H

#include <cstdint>
#include "Engine/Source/Gx/Types.h"
#include "Engine/Source/Tempest/CImVector.h"

namespace ParticleFade {

inline uint8_t ScaleChannel(uint8_t channel, float scale) {
    return static_cast<uint8_t>(channel * scale + 0.5f);
}

// The colour a particle vertex of this blend takes under the model's fade (0..1); its alpha is left as it is.
inline CImVector Apply(CImVector color, uint32_t blend, float alphaScale) {
    if (blend != GxBlend_BlendAdd || alphaScale >= 1.0f) {
        return color;
    }

    float scale = alphaScale > 0.0f ? alphaScale : 0.0f;
    color.r = ScaleChannel(color.r, scale);
    color.g = ScaleChannel(color.g, scale);
    color.b = ScaleChannel(color.b, scale);
    return color;
}

}

#endif
