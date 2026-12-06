// SPDX-License-Identifier: GPL-3.0-or-later
// The depth fade's rules, without a device (M2DepthFade.h draws with them).

#ifndef ENGINE_SOURCE_MODEL2_M2DEPTHFADERULE_H
#define ENGINE_SOURCE_MODEL2_M2DEPTHFADERULE_H

#include "Engine/Source/Gx/Types.h"
#include "Engine/Source/Model2/Types.h"
#include <algorithm>
#include <cctype>
#include <cstdint>

namespace M2DepthFadeRule {

// The CVar modelDepthFade: 0 off; 1 blended batches fade where they near the world behind them; 2 they draw the
// scene's depth instead (a check of the depth they read).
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

// The CVar modelDepthFadeModels: the models that fade, by the first folder of their path. Items, characters and
// creatures are left alone by default: their batches sit on the body they belong to.
enum Models : int32_t {
    MODELS_ALL = 0,
    MODELS_WORLD = 1, // the spells, particles and world folders
    MODELS_EFFECTS = 2, // the spells and particles folders
};

inline Models ClampedModels(int32_t models) {
    return models <= MODELS_ALL ? MODELS_ALL : models >= MODELS_EFFECTS ? MODELS_EFFECTS : MODELS_WORLD;
}

// Whether @p path starts with the folder @p folder (either separator, any case).
inline bool InFolder(const char* path, const char* folder) {
    size_t i = 0;
    for (; folder[i]; ++i) {
        if (!path[i] || std::tolower(static_cast<unsigned char>(path[i])) != folder[i]) {
            return false;
        }
    }
    return path[i] == '\\' || path[i] == '/';
}

inline bool ModelFades(const char* path, Models models) {
    if (models == MODELS_ALL) {
        return true;
    }
    if (!path) {
        return false;
    }
    if (InFolder(path, "spells") || InFolder(path, "particles")) {
        return true;
    }
    return models == MODELS_WORLD && InFolder(path, "world");
}

// How a blend takes the fade: the alpha by its share of it; the colour toward the neutral colour by its share, where
// the blend's factors ignore the alpha (the neutral colour is what leaves the target as it is).
struct Share {
    float alpha;
    float colour;
    float neutral;
};

// From the Gx blend the batch draws with; false when it does not fade.
inline bool ShareOf(uint32_t gxBlend, Share& out) {
    switch (gxBlend) {
    case GxBlend_Alpha:
    case GxBlend_Add:
        out = { 1.0f, 0.0f, 0.0f };
        return true;
    case GxBlend_Mod:
        out = { 1.0f, 1.0f, 1.0f };
        return true;
    case GxBlend_Mod2x:
        out = { 1.0f, 1.0f, 0.5f };
        return true;
    case GxBlend_NoAlphaAdd:
    case GxBlend_BlendAdd:
        out = { 1.0f, 1.0f, 0.0f };
        return true;
    default:
        return false;
    }
}

// What decides whether a batch fades.
struct Batch {
    Mode mode;
    bool vulkan;
    M2PASS pass; // the opaque pass draws before the world's depth is whole
    uint32_t gxBlend;
    bool depthOnly; // an element drawn into the depth alone
    bool writesDepth; // a batch writing depth would read the depth it changes
    bool worldScene; // the world's models, not the interface's
    bool modelFades; // ModelFades for its path
    // Laid on the ground (M2GroundConform.h): it would fade by its small height over the ground it now follows.
    bool conformed = false;
};

inline bool Fades(const Batch& batch) {
    Share share;
    return batch.mode == MODE_FADE && batch.vulkan && batch.pass != M2PASS_0 && !batch.depthOnly && !batch.writesDepth &&
           batch.worldScene && batch.modelFades && !batch.conformed && ShareOf(batch.gxBlend, share);
}

// A pixel register: a depth-buffer value's distance is x / (raw - y); zw one over the scene's size, for vPos.
struct Row {
    float x, y, z, w;
};

// From the projection's z column (c2 its third row's, d2 its fourth's: D3D9's row vectors), through the viewport's
// depth range [zMin, zMax].
inline Row DepthRow(float c2, float d2, float width, float height, float zMin = 0.0f, float zMax = 1.0f) {
    const float range = zMax - zMin;
    return { d2 * range, zMin + c2 * range, width > 0.0f ? 1.0f / width : 0.0f, height > 0.0f ? 1.0f / height : 0.0f };
}

// The CVars modelDepthFadeScale (one over the yards a batch fades over) and modelDepthFadeExponent.
constexpr float SCALE_MIN = 0.1f;
constexpr float SCALE_MAX = 10.0f;
constexpr float EXPONENT_MIN = 0.25f;
constexpr float EXPONENT_MAX = 4.0f;

inline float ClampedScale(float scale) {
    return std::clamp(scale, SCALE_MIN, SCALE_MAX);
}

inline float ClampedExponent(float exponent) {
    return std::clamp(exponent, EXPONENT_MIN, EXPONENT_MAX);
}

// The device's three rows (wxl_gx_vk_backend::depth_fade): the depth row; the scale, exponent and shares; the neutral
// colour.
struct Rows {
    Row depth;
    Row fade;
    Row neutral;
};

inline Rows FadeRows(const Row& depth, float scale, float exponent, const Share& share) {
    return { depth, { ClampedScale(scale), ClampedExponent(exponent), share.alpha, share.colour },
             { share.neutral, share.neutral, share.neutral, 0.0f } };
}

}

#endif
