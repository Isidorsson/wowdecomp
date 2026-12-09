// SPDX-License-Identifier: GPL-3.0-or-later
// The edge fade's rules (M2EdgeFadeDraw.h), apart from the device so the tests can take them.

#ifndef ENGINE_SOURCE_MODEL2_M2EDGEFADERULE_H
#define ENGINE_SOURCE_MODEL2_M2EDGEFADERULE_H

#include <cstdint>
#include <cstring>
#include "Engine/Source/Model2/M2DepthFadeRule.h"
#include "Engine/Source/Model2/M2EdgeFade.h"

namespace M2EdgeFadeRule {

// The modelEdgeFade CVar.
enum Mode : int32_t {
    MODE_OFF = 0,
    MODE_ON = 1,
    MODE_RECORDS = 2,   // Only batches with an EDGF record fade; those on the older curve (M2EdgeFade::LEGACY) do not.
};

inline Mode Clamped(int32_t mode) {
    return mode == MODE_ON || mode == MODE_RECORDS ? static_cast<Mode>(mode) : MODE_OFF;
}

// The client vertex programs an edge-fade program stands in for, in the order of cmake/M2Programs.cmake's tables.
enum Kind : int32_t {
    KIND_NONE = -1,
    KIND_T1 = 0,
    KIND_T1_T2 = 1,
    KIND_ENV = 2,
};

constexpr const char* PIXEL_PREFIX = "Combiners_";

// A stock effect's name is its vertex program's then its pixel program's (CM2Shared::GetEffect). The kind of its
// vertex program, and in pixel where its pixel program's name starts; KIND_NONE for programs we have no stand-in for.
inline Kind KindOf(const char* effectName, const char** pixel) {
    static const struct {
        const char* vertex;
        Kind kind;
    } kinds[] = { { "Diffuse_T1", KIND_T1 }, { "Diffuse_T1_T2", KIND_T1_T2 }, { "Diffuse_Env", KIND_ENV } };

    const char* at = effectName ? std::strstr(effectName, PIXEL_PREFIX) : nullptr;
    if (!at) {
        return KIND_NONE;
    }
    const size_t length = static_cast<size_t>(at - effectName);
    for (const auto& k : kinds) {
        if (std::strlen(k.vertex) == length && std::strncmp(effectName, k.vertex, length) == 0) {
            *pixel = at;
            return k.kind;
        }
    }
    return KIND_NONE;
}

constexpr uint32_t LIGHTINGS = 6;   // unlit, then lit with 0 to 4 local lights
constexpr uint32_t SHADOWS = 3;
constexpr uint32_t INFLUENCES = 3;
constexpr uint32_t PROGRAMS = LIGHTINGS * SHADOWS * INFLUENCES;

// The client's vertex permutation (lit + 2 * (local lights + 5 * (influences + 3 * shadow))) as an index into a kind's
// table. An unlit permutation's local lights draw nothing, so they share the unlit program.
inline uint32_t ProgramIndex(uint32_t permutation) {
    const uint32_t lit = permutation & 1;
    const uint32_t lights = (permutation / 2) % 5;
    const uint32_t influences = (permutation / 10) % INFLUENCES;
    const uint32_t shadow = (permutation / 30) % SHADOWS;
    const uint32_t lighting = lit ? 1 + lights : 0;
    return (influences * SHADOWS + shadow) * LIGHTINGS + lighting;
}

// The vertex registers the programs read (Programs/EdgeFadeVertex.hlsl): EdgeFade, then EdgeShare.
constexpr uint32_t FADE_REGISTER = 240;
constexpr uint32_t SHARE_REGISTER = 242;

struct Rows {
    float fade[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    float share[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
};

// The rows a batch of the fade draws with under the Gx blend gxBlend. The fade scales the alpha, and the colour toward
// black where the blend ignores the alpha (M2DepthFadeRule::ShareOf). A blend whose neutral colour is not black (Mod,
// Mod2x) cannot be reached by scaling the vertex colour, so it does not fade, nor does an opaque one.
inline Rows RowsOf(const M2EdgeFade::Fade& fade, uint32_t gxBlend, Mode mode) {
    Rows rows;
    rows.fade[0] = fade.start;
    rows.fade[1] = fade.scale;
    rows.fade[2] = fade.exponent;

    M2DepthFadeRule::Share share;
    const bool skipped = mode == MODE_OFF || (mode == MODE_RECORDS && (fade.flags & M2EdgeFade::LEGACY));
    if (skipped || !fade.Fades() || !M2DepthFadeRule::ShareOf(gxBlend, share) || share.neutral != 0.0f) {
        return rows;
    }
    rows.share[0] = share.alpha;
    rows.share[1] = share.colour;
    return rows;
}

}

#endif
