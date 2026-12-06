// SPDX-License-Identifier: GPL-3.0-or-later
// Pure part of the ground conform, kept free of device calls so it can be unit tested: model and batch selection,
// plus the matrices and volume that M2GroundConform.cpp feeds to its two passes.
//
// All geometry here lives in camera space (CM2Scene::m_view; row vectors, v' = v * M). A model's m_matrixF4 already
// maps its own coordinates into camera space, and the client's model vertex programs turn a camera-space position
// into a clip position with the four constants c2-c5 that CShaderEffect::UpdateProjMatrix uploads. Replacing just
// those four constants is enough to redirect a batch's draw into the offscreen target.
//
// Not confirmed: nothing in the retail data says which flat models hug the terrain. The guess here is a model from
// the spells folder whose bounds are a thin, level slab, hanging free (a spell kit drops such effects at a unit's
// feet) or on its parent's base attachment. Every threshold below is a starting value for tuning in game.

#ifndef ENGINE_SOURCE_MODEL2_M2GROUNDCONFORMRULE_H
#define ENGINE_SOURCE_MODEL2_M2GROUNDCONFORMRULE_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include "Engine/Source/Gx/Types.h"
#include "Engine/Source/Model2/Attachment.h"
#include "Engine/Source/Model2/M2DepthFadeRule.h"
#include "Engine/Source/Tempest/C44Matrix.h"
#include "Engine/Source/Tempest/CAaBox.h"

namespace M2GroundConformRule {

// Effects smaller than this many yards across keep their flat draw: the conform would not show.
constexpr float MIN_WIDTH = 1.0f;
// Smallest cosine between the model's z axis and world up still treated as lying flat (roughly 11 degrees of tilt).
constexpr float MIN_UP_COSINE = 0.98f;
// Padding around the bounds inside the offscreen target, per side, as a fraction of the larger extent.
constexpr float PADDING = 0.08f;
// Vertical search grows with the half-width by this ratio (tan 19 degrees), so a slope that steep still meets the
// effect's rim.
constexpr float SLOPE_RATIO = 0.35f;
// Ratio of the search above the effect to the search below it; small, so units standing in it are not painted.
constexpr float ABOVE_RATIO = 0.4f;
// Composite pass weighting: ground whose normal is within acos(FACING_FULL) of up gets full weight, below FACING_NONE none;
// the last END_SPAN of the search range at either end ramps to zero.
constexpr float FACING_NONE = 0.35f;
constexpr float FACING_FULL = 0.7f;
constexpr float END_SPAN = 0.3f;

// The CVars modelGroundConformFlatness (a sheet's height over its width), modelGroundConformReach (yards under the
// sheet the ground is looked for) and modelGroundConformResolution (the offscreen target's side, a power of two).
constexpr float FLATNESS_MIN = 0.005f;
constexpr float FLATNESS_MAX = 0.5f;
constexpr float REACH_MIN = 0.5f;
constexpr float REACH_MAX = 20.0f;
constexpr uint32_t RESOLUTION_MIN = 128;
constexpr uint32_t RESOLUTION_MAX = 2048;

inline float ClampedFlatness(float flatness) {
    return std::clamp(flatness, FLATNESS_MIN, FLATNESS_MAX);
}

inline float ClampedReach(float reach) {
    return std::clamp(reach, REACH_MIN, REACH_MAX);
}

// The largest power of two not over @p resolution, within the bounds.
inline uint32_t ClampedResolution(int32_t resolution) {
    uint32_t size = RESOLUTION_MIN;
    while (size < RESOLUTION_MAX && static_cast<int64_t>(size) * 2 <= resolution) {
        size *= 2;
    }
    return size;
}

// The first check a model failed, or NONE when it is conformed.
enum class Skip : uint8_t {
    NONE,
    NOT_SPELL, // path outside the spells folder
    NOT_FLAT, // bounds too thick for the flatness setting, or empty
    TOO_SMALL, // spans less than MIN_WIDTH yards once scaled
    NOT_AT_BASE, // hangs on an attachment other than ATTACH_UNITEFFECT_BASE
    TILTED, // its z axis leans more than MIN_UP_COSINE allows
};

struct Model {
    const char* path;
    CAaBox box; // the model's own bounds
    C44Matrix toView; // CM2Model::m_matrixF4
    C44Matrix view; // CM2Scene::m_view; row c is world up in camera space
    bool attached;
    uint32_t attachmentId;
    float flatness;
};

inline float RowLength(float x, float y, float z) {
    return std::sqrt(x * x + y * y + z * z);
}

// Cosine of the angle between the model's z axis and world up, compared in camera space.
inline float UpCosine(const C44Matrix& toView, const C44Matrix& view) {
    const float model = RowLength(toView.c0, toView.c1, toView.c2);
    const float world = RowLength(view.c0, view.c1, view.c2);
    if (!(model > 0.0f) || !(world > 0.0f)) {
        return 0.0f;
    }
    return (toView.c0 * view.c0 + toView.c1 * view.c1 + toView.c2 * view.c2) / (model * world);
}

inline Skip Verdict(const Model& model) {
    if (!M2DepthFadeRule::InFolder(model.path ? model.path : "", "spells")) {
        return Skip::NOT_SPELL;
    }
    const C3Vector size = { model.box.t.x - model.box.b.x, model.box.t.y - model.box.b.y, model.box.t.z - model.box.b.z };
    const float across = std::max(size.x, size.y);
    if (!(across > 0.0f) || std::fabs(size.z) > model.flatness * across) {
        return Skip::NOT_FLAT;
    }
    const C44Matrix& m = model.toView;
    const float width = std::max(size.x * RowLength(m.a0, m.a1, m.a2), size.y * RowLength(m.b0, m.b1, m.b2));
    if (width < MIN_WIDTH) {
        return Skip::TOO_SMALL;
    }
    if (model.attached && model.attachmentId != ATTACH_UNITEFFECT_BASE) {
        return Skip::NOT_AT_BASE;
    }
    if (UpCosine(model.toView, model.view) < MIN_UP_COSINE) {
        return Skip::TILTED;
    }
    return Skip::NONE;
}

// How the offscreen target is blended over the scene, chosen from the batch's own Gx blend.
enum class Composite : uint8_t {
    NONE, // opaque, alpha key, Mod and Mod2x depend on the pixels beneath, which the empty target lacks
    ADD, // Add, NoAlphaAdd: target rgb is the summed contribution; composite with One, One
    OVER, // Alpha: target rgb is premultiplied, its alpha a*a; the pass takes sqrt, then One, InvSrcAlpha
    OVER_PREMULTIPLIED, // BlendAdd: target is premultiplied already; composite One, InvSrcAlpha
};

inline Composite CompositeOf(uint32_t gxBlend) {
    switch (gxBlend) {
    case GxBlend_Add:
    case GxBlend_NoAlphaAdd:
        return Composite::ADD;
    case GxBlend_Alpha:
        return Composite::OVER;
    case GxBlend_BlendAdd:
        return Composite::OVER_PREMULTIPLIED;
    default:
        return Composite::NONE;
    }
}

// Gx blend state for the composite pass.
inline uint32_t CompositeBlend(Composite composite) {
    return composite == Composite::ADD ? GxBlend_NoAlphaAdd : GxBlend_BlendAdd;
}

// The per-batch inputs to Conforms.
struct Batch {
    bool on; // the CVar modelGroundConform
    bool vulkan; // the scene depth on sampler 13 exists only there
    bool worldScene;
    uint32_t gxBlend;
    bool writesDepth; // solid parts keep their normal draw
    bool depthOnly;
    bool liquidClip; // the liquid clip plane is set in the camera's clip space, wrong for the target
    Skip skip; // Verdict of the batch's model
};

inline bool Conforms(const Batch& batch) {
    return batch.on && batch.vulkan && batch.worldScene && !batch.writesDepth && !batch.depthOnly && !batch.liquidClip &&
           batch.skip == Skip::NONE && CompositeOf(batch.gxBlend) != Composite::NONE;
}

// Everything the two passes need, in camera space.
struct Passes {
    C44Matrix projection; // replaces c2-c5 offscreen: camera space to target clip, padded bounds filling it, z 0.5
    C44Matrix frame; // dot rows a, b, c give target u, v and the signed height h (-1 bottom, +1 top of the search)
    C3Vector up; // the model's unit z axis in camera space
    C3Vector corners[36]; // triangle list of the search volume's back faces
    uint32_t vertexCount;
    float below; // search distance in yards below and above the model's mid plane
    float above;
};

// Model space to (u, v, h). v grows downward to match texture rows.
inline C44Matrix FrameOfModel(float cx, float cy, float hx, float hy, float mz, float hz) {
    return C44Matrix(1.0f / (2.0f * hx), 0.0f, 0.0f, 0.0f,
        0.0f, -1.0f / (2.0f * hy), 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f / hz, 0.0f,
        (hx - cx) / (2.0f * hx), (cy + hy) / (2.0f * hy), -mz / hz, 1.0f);
}

// Model space to the target's clip space: padded bounds become [-1, 1].
inline C44Matrix TargetOfModel(float cx, float cy, float hx, float hy) {
    return C44Matrix(1.0f / hx, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f / hy, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f,
        -cx / hx, -cy / hy, 0.5f, 1.0f);
}

// Back faces of the search volume as seen from @p eye (model space). Drawing only those covers every pixel of the
// volume exactly once, whether the camera is outside it or inside it.
inline uint32_t BoxFaces(const C3Vector& lo, const C3Vector& hi, const C3Vector& eye, const C44Matrix& toView, C3Vector (&out)[36]) {
    const float low[3] = { lo.x, lo.y, lo.z };
    const float high[3] = { hi.x, hi.y, hi.z };
    const float at[3] = { eye.x, eye.y, eye.z };
    uint32_t count = 0;
    for (int32_t axis = 0; axis < 3; axis++) {
        for (int32_t side = 0; side < 2; side++) {
            if (side ? at[axis] >= high[axis] : at[axis] <= low[axis]) {
                continue;
            }
            const int32_t u = (axis + 1) % 3;
            const int32_t v = (axis + 2) % 3;
            const int32_t quad[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
            const int32_t order[6] = { 0, 1, 2, 0, 2, 3 };
            for (int32_t k : order) {
                float p[3];
                p[axis] = side ? high[axis] : low[axis];
                p[u] = quad[k][0] ? high[u] : low[u];
                p[v] = quad[k][1] ? high[v] : low[v];
                out[count++] = C3Vector(p[0], p[1], p[2]) * toView;
            }
        }
    }
    return count;
}

// Fills @p out for a model with bounds @p box and m_matrixF4 @p toView, searching at least @p reach yards below.
// False for a degenerate matrix.
inline bool Build(const CAaBox& box, const C44Matrix& toView, float reach, Passes& out) {
    const float sx = RowLength(toView.a0, toView.a1, toView.a2);
    const float sy = RowLength(toView.b0, toView.b1, toView.b2);
    const float sz = RowLength(toView.c0, toView.c1, toView.c2);
    const float determinant = toView.Determinant();
    if (!(sx > 0.0f) || !(sy > 0.0f) || !(sz > 0.0f) || !(std::fabs(determinant) > 1e-12f)) {
        return false;
    }
    const C44Matrix toModel = toView.Inverse(determinant);

    const float wx = box.t.x - box.b.x;
    const float wy = box.t.y - box.b.y;
    const float margin = PADDING * std::max(wx, wy);
    const float cx = 0.5f * (box.b.x + box.t.x);
    const float cy = 0.5f * (box.b.y + box.t.y);
    const float cz = 0.5f * (box.b.z + box.t.z);
    const float hx = 0.5f * wx + margin;
    const float hy = 0.5f * wy + margin;
    const float slope = SLOPE_RATIO * std::max(hx * sx, hy * sy);
    out.below = std::max(reach, slope);
    out.above = std::max(ABOVE_RATIO * reach, slope);
    const float hz = 0.5f * (out.below + out.above) / sz;
    const float mz = cz + 0.5f * (out.above - out.below) / sz;

    out.projection = (toModel * TargetOfModel(cx, cy, hx, hy)).Transpose();
    out.frame = (toModel * FrameOfModel(cx, cy, hx, hy, mz, hz)).Transpose();
    out.up = C3Vector(toView.c0 / sz, toView.c1 / sz, toView.c2 / sz);

    const C3Vector eye(toModel.d0, toModel.d1, toModel.d2);
    out.vertexCount = BoxFaces(C3Vector(cx - hx, cy - hy, mz - hz), C3Vector(cx + hx, cy + hy, mz + hz), eye, toView, out.corners);
    return true;
}

}

#endif
