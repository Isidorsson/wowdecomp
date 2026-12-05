// SPDX-License-Identifier: GPL-3.0-or-later
// The depth fade spike's rules, without a device (M2DepthFade.h draws with them).

#ifndef ENGINE_SOURCE_MODEL2_M2DEPTHFADERULE_H
#define ENGINE_SOURCE_MODEL2_M2DEPTHFADERULE_H

#include "Engine/Source/Model2/Types.h"
#include <cstdint>

namespace M2DepthFadeRule {

// The CVar modelDepthFade: 0 off; 1 the fade (not built yet: as 0); 2 blended batches draw the scene's depth.
enum Mode : int32_t {
    MODE_OFF = 0,
    MODE_FADE = 1,
    MODE_DEBUG = 2,
};

inline Mode Clamped(int32_t mode) {
    return mode <= MODE_OFF ? MODE_OFF : mode >= MODE_DEBUG ? MODE_DEBUG : MODE_FADE;
}

inline bool Blended(M2BLEND blend) {
    return blend >= M2BLEND_ALPHA && blend < M2BLEND_COUNT;
}

// Only the Vulkan device gives a program the scene's depth (on sampler 13).
inline bool Debugs(Mode mode, bool vulkan, M2BLEND blend) {
    return mode == MODE_DEBUG && vulkan && Blended(blend);
}

// A pixel register: a depth-buffer value's distance is x / (raw - y); zw one over the scene's size, for vPos.
struct Row {
    float x, y, z, w;
};

// From the projection's z column (c2 its third row's, d2 its fourth's: D3D9's row vectors).
inline Row DepthRow(float c2, float d2, float width, float height) {
    return { d2, c2, width > 0.0f ? 1.0f / width : 0.0f, height > 0.0f ? 1.0f / height : 0.0f };
}

}

#endif
