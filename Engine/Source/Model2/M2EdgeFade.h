// SPDX-License-Identifier: GPL-3.0-or-later
// A retail model's edge fade, carried inside its converted file (ported from wxl-modern-m2 render/EdgeFade.hpp). Retail
// shader effects 19, 21, 25 and 33 fade a batch's alpha toward its silhouette: by pow(saturate((|N.V| - start) * scale),
// exponent), where |N.V| is how squarely the surface faces the eye. A batch whose second flags (geosetIndex) carry
// BATCH_HAS_RECORD takes its numbers from the model's EDGF chunk; the others fade by the older programs' curve (LEGACY).
//
// The converter writes the fades of every view after the converted MD20 and before the physics rig (M2Rig.h stays
// last), closed by a footer found from the rig's start, or from the file's end when there is no rig:
//   uint32 views; per view: uint32 count, then count ENTRY_SIZE entries in batch order: uint32 batch (the view's skin
//   batch index), uint8 effect (retail's), uint8 flags (LEGACY), uint16 0, float start, scale, exponent.
//   Footer, FOOTER_SIZE bytes: uint32 size of what precedes it, "EDG1".
// The 3.3.5 loader reads a model by the offsets of its header, so these bytes are never seen by it.
//
// Not confirmed, taken from upstream's reading (retail's code is not available): a flagged batch takes the record whose
// index is the number of flagged batches before it in its skin, the last record when it is past them; an EDGF record
// is RECORD_SIZE bytes of which the first three floats are the dot product of full opacity, the one the fade starts at,
// and the exponent.
// Header-only: the converter (C++17) and the client's model code share it.

#ifndef ENGINE_SOURCE_MODEL2_M2EDGEFADE_H
#define ENGINE_SOURCE_MODEL2_M2EDGEFADE_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#include "Engine/Source/Model2/M2Rig.h"

namespace M2EdgeFade {

constexpr size_t RECORD_SIZE = 0x18;          // An EDGF record.
constexpr uint16_t BATCH_HAS_RECORD = 0x8;    // A retail batch's second flags: it has an EDGF record.
constexpr uint16_t RETAIL_EFFECT = 0x8000;    // A retail batch shader naming an effect.
constexpr uint16_t RETAIL_EFFECT_MASK = 0x7FFF;

constexpr uint8_t LEGACY = 0x1;               // Entry flags: the fade is the older curve, not an EDGF record.

constexpr size_t ENTRY_SIZE = 20;
constexpr size_t FOOTER_SIZE = 8;
constexpr char MAGIC[4] = { 'E', 'D', 'G', '1' };

// A batch's fade, as its vertex program reads it.
struct Fade {
    uint8_t effect = 0;     // Retail's effect; 0 for a batch that does not fade.
    uint8_t flags = 0;
    float start = 0.0f;     // The |N.V| the fade starts at.
    float scale = 0.0f;     // One over the span from start to full opacity.
    float exponent = 1.0f;

    bool Fades() const { return effect != 0; }
};

struct Entry {
    uint32_t batch;
    Fade fade;
};

// The older programs' curve, saturate(2.7 d^2 - 0.4), written as a ramp: 0 at d = 0.385, 1 at d = 0.72, exponent 1.22
// (the two stay within 0.013 of each other between). Upstream's reading of retail's most common EDGF record.
constexpr float LEGACY_START = 0.385f;
constexpr float LEGACY_FULL = 0.72f;
constexpr float LEGACY_EXPONENT = 1.22f;

// Whether a retail batch shader is one of the edge-fade effects.
inline bool IsEdgeEffect(uint16_t shader) {
    if (!(shader & RETAIL_EFFECT)) {
        return false;
    }
    switch (shader & RETAIL_EFFECT_MASK) {
        case 19:
        case 21:
        case 25:
        case 33:
            return true;
        default:
            return false;
    }
}

inline Fade Ramp(uint8_t effect, float full, float start, float exponent, uint8_t flags) {
    Fade fade;
    fade.effect = effect;
    fade.flags = flags;
    fade.start = start;
    fade.scale = 1.0f / (full - start);
    fade.exponent = exponent;
    return fade;
}

inline Fade LegacyFade(uint8_t effect) {
    return Ramp(effect, LEGACY_FULL, LEGACY_START, LEGACY_EXPONENT, LEGACY);
}

// The fade of a retail batch of shader and second flags, the ordinal-th flagged batch of its skin, from the model's EDGF
// chunk: none for a batch of another effect, a flagged batch of an empty chunk, or a record that is not a ramp.
inline Fade FadeOf(uint16_t shader, uint16_t flags2, uint32_t ordinal, const std::vector<uint8_t>& edgf) {
    if (!IsEdgeEffect(shader)) {
        return {};
    }

    uint8_t effect = static_cast<uint8_t>(shader & RETAIL_EFFECT_MASK);
    if (!(flags2 & BATCH_HAS_RECORD)) {
        return LegacyFade(effect);
    }

    size_t records = edgf.size() / RECORD_SIZE;
    if (!records) {
        return {};
    }

    float record[3];
    std::memcpy(record, edgf.data() + RECORD_SIZE * (ordinal < records ? ordinal : records - 1), sizeof(record));
    float full = record[0];
    float start = record[1];
    float exponent = record[2];
    if (!std::isfinite(full) || !std::isfinite(start) || !std::isfinite(exponent) || full <= start || exponent <= 0.0f) {
        return {};
    }
    return Ramp(effect, full, start, exponent, 0);
}

namespace Detail {
template <typename T>
inline void Put(std::vector<uint8_t>& out, T value) {
    size_t at = out.size();
    out.resize(at + sizeof(T));
    std::memcpy(out.data() + at, &value, sizeof(T));
}

template <typename T>
inline T Get(const uint8_t* at) {
    T value;
    std::memcpy(&value, at, sizeof(T));
    return value;
}

// Where the carried blocks end: the rig's start, or the file's end without one.
inline size_t CarriedEnd(const uint8_t* file, size_t size) {
    M2Rig::Carried rig;
    return M2Rig::Find(file, size, rig) ? static_cast<size_t>(rig.bytes - file) : size;
}
}

// views' fades appended to model under a footer. False, model unchanged, when no view has one or model already carries a
// rig (the rig must stay last).
inline bool Append(std::vector<uint8_t>& model, const std::vector<std::vector<Entry>>& views) {
    bool any = false;
    for (const std::vector<Entry>& view : views) {
        any = any || !view.empty();
    }

    M2Rig::Carried rig;
    if (!any || M2Rig::Find(model.data(), model.size(), rig)) {
        return false;
    }

    std::vector<uint8_t> block;
    Detail::Put<uint32_t>(block, static_cast<uint32_t>(views.size()));
    for (const std::vector<Entry>& view : views) {
        Detail::Put<uint32_t>(block, static_cast<uint32_t>(view.size()));
        for (const Entry& entry : view) {
            Detail::Put<uint32_t>(block, entry.batch);
            Detail::Put<uint8_t>(block, entry.fade.effect);
            Detail::Put<uint8_t>(block, entry.fade.flags);
            Detail::Put<uint16_t>(block, 0);
            Detail::Put<float>(block, entry.fade.start);
            Detail::Put<float>(block, entry.fade.scale);
            Detail::Put<float>(block, entry.fade.exponent);
        }
    }

    Detail::Put<uint32_t>(block, static_cast<uint32_t>(block.size()));
    block.insert(block.end(), MAGIC, MAGIC + sizeof(MAGIC));
    model.insert(model.end(), block.begin(), block.end());
    return true;
}

// The fades a model file carries.
struct Carried {
    const uint8_t* bytes = nullptr;   // uint32 views, then the views.
    size_t size = 0;
};

// The block file carries, from its footer. False for a file without one, or a block that does not fit the file.
inline bool Find(const uint8_t* file, size_t size, Carried& out) {
    if (!file) {
        return false;
    }

    size_t end = Detail::CarriedEnd(file, size);
    if (end < FOOTER_SIZE || std::memcmp(file + end - sizeof(MAGIC), MAGIC, sizeof(MAGIC)) != 0) {
        return false;
    }

    uint32_t block = Detail::Get<uint32_t>(file + end - FOOTER_SIZE);
    if (block < sizeof(uint32_t) || block > end - FOOTER_SIZE) {
        return false;
    }

    out.bytes = file + end - FOOTER_SIZE - block;
    out.size = block;
    return true;
}

// The fade of view's batch; none when the view lists no fade for it, or the block is cut short.
inline Fade FadeOf(const Carried& carried, uint32_t view, uint32_t batch) {
    const uint8_t* at = carried.bytes;
    const uint8_t* end = carried.bytes + carried.size;
    if (!at || end - at < 4 || view >= Detail::Get<uint32_t>(at)) {
        return {};
    }
    at += 4;

    for (uint32_t v = 0; v <= view; v++) {
        if (end - at < 4) {
            return {};
        }
        uint32_t count = Detail::Get<uint32_t>(at);
        at += 4;
        if (static_cast<size_t>(end - at) / ENTRY_SIZE < count) {
            return {};
        }
        if (v < view) {
            at += size_t(count) * ENTRY_SIZE;
            continue;
        }

        for (uint32_t i = 0; i < count; i++, at += ENTRY_SIZE) {
            if (Detail::Get<uint32_t>(at) != batch) {
                continue;
            }
            Fade fade;
            fade.effect = at[4];
            fade.flags = at[5];
            fade.start = Detail::Get<float>(at + 8);
            fade.scale = Detail::Get<float>(at + 12);
            fade.exponent = Detail::Get<float>(at + 16);
            return fade;
        }
    }
    return {};
}

}

#endif
