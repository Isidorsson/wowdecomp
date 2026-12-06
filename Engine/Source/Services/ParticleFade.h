// SPDX-License-Identifier: GPL-3.0-or-later
// Not in the original: a fading model's particles of blend add (modern M2 blend 7, GxBlend_BlendAdd). The emitter puts
// the model's fade only in each vertex's alpha (CParticleEmitter2::m_alphaScale), and blend add (One + InvSrcAlpha) adds
// the colour unscaled by that alpha, so the glow would stay whole. Such a draw takes GxBlend_BlendAddFaded, whose source
// factor is the device's blend factor, set to the fade. No client state, so the tests build it alone; CM2SceneRender
// applies it after each particle draw's SetupMaterial.

#ifndef ENGINE_SOURCE_SERVICES_PARTICLEFADE_H
#define ENGINE_SOURCE_SERVICES_PARTICLEFADE_H

#include <cstdint>
#include "Engine/Source/Gx/Types.h"

namespace ParticleFade {

struct State {
    uint32_t blend;
    // GxRs_BlendFactor, read only by GxBlend_BlendAddFaded.
    float factor;
};

inline float Clamped(float alphaScale) {
    return alphaScale < 0.0f ? 0.0f : alphaScale > 1.0f ? 1.0f : alphaScale;
}

// The device blend of a particle draw of this blend under its model's fade; a device without a blend factor keeps the
// whole glow.
inline State StateFor(uint32_t blend, float alphaScale, bool blendFactor) {
    if (blend != GxBlend_BlendAdd || alphaScale >= 1.0f || !blendFactor) {
        return { blend, 1.0f };
    }
    return { GxBlend_BlendAddFaded, Clamped(alphaScale) };
}

// Whether two emitters of this blend may share one batched draw: a draw has one blend factor, so blend add's fades must match.
inline bool SameDraw(uint32_t blend, float alphaScale, float otherAlphaScale) {
    return blend != GxBlend_BlendAdd || Clamped(alphaScale) == Clamped(otherAlphaScale);
}

}

#endif
