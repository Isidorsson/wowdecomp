// SPDX-License-Identifier: GPL-3.0-or-later
// Not in the original: retail ribbons of an opaque material (M2 blend 0) whose texture has an alpha channel. The client
// draws a ribbon's blend 0 opaque with its alpha ignored, so such a ribbon is a solid band with black edges where its
// texture is clear. It is drawn additive instead, without writing depth, as wxl-modern-m2 reads retail; not confirmed
// against retail. CRibbonEmitter::Render asks per material at draw time, as a texture's alpha bits are known once it loads.

#ifndef ENGINE_SOURCE_SERVICES_RIBBONBLEND_H
#define ENGINE_SOURCE_SERVICES_RIBBONBLEND_H

#include <cstdint>
#include "Engine/Source/Gx/Types.h"

namespace RibbonBlend {

struct Draw {
    uint32_t blend;
    uint32_t depthWrite;
};

// The blend and depth write a ribbon material draws with; retail is whether the ribbon is a retail model's.
inline Draw For(uint32_t blend, uint32_t depthWrite, uint8_t alphaBits, bool retail) {
    if (!retail || blend != GxBlend_Opaque || !alphaBits) {
        return { blend, depthWrite };
    }
    return { GxBlend_Add, 0 };
}

}

#endif
