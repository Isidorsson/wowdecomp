// SPDX-License-Identifier: GPL-3.0-or-later
// A model's physics rig carried inside its own file: the retail converter appends the rig (a PFDC chunk's data or a
// .phys file, as retail ships it) after the converted MD20, closed by a footer the client finds from the file's end.
// The 3.3.5 loader reads a model by the offsets of its header, so bytes past its data are never seen by it. A model
// fitted after conversion (a helm moved onto a 3.3.5 head) carries the fit, for the rig to follow its points.
//
// Footer, the file's last RIG_FOOTER_SIZE bytes: uint32 rig size, float scale, float shift x, y, z, "RIG1".
// Header-only: the converter (C++17) and the client's model code share it.

#ifndef ENGINE_SOURCE_MODEL2_M2RIG_H
#define ENGINE_SOURCE_MODEL2_M2RIG_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace M2Rig {

constexpr size_t RIG_FOOTER_SIZE = 24;

namespace Footer {
constexpr char MAGIC[4] = { 'R', 'I', 'G', '1' };
constexpr size_t SIZE_AT = 0;
constexpr size_t SCALE_AT = 4;
constexpr size_t SHIFT_AT = 8;
constexpr size_t MAGIC_AT = 20;
}

// The rig a model carries and the fit its points were given: a point p of the rig is drawn at (p - shift) / scale.
struct Carried {
    const uint8_t* bytes = nullptr;
    size_t size = 0;
    float scale = 1.0f;
    float shift[3] = {};
};

// The rig file carries, from its footer. False for a file without one, or a footer whose rig does not fit the file.
inline bool Find(const uint8_t* file, size_t size, Carried& out) {
    if (!file || size < RIG_FOOTER_SIZE) {
        return false;
    }

    const uint8_t* at = file + size - RIG_FOOTER_SIZE;
    if (std::memcmp(at + Footer::MAGIC_AT, Footer::MAGIC, sizeof(Footer::MAGIC)) != 0) {
        return false;
    }

    uint32_t rig;
    float scale;
    std::memcpy(&rig, at + Footer::SIZE_AT, sizeof(rig));
    std::memcpy(&scale, at + Footer::SCALE_AT, sizeof(scale));
    if (!rig || rig > size - RIG_FOOTER_SIZE || !(scale > 0.0f)) {
        return false;
    }

    out.bytes = at - rig;
    out.size = rig;
    out.scale = scale;
    std::memcpy(out.shift, at + Footer::SHIFT_AT, sizeof(out.shift));
    return true;
}

// The carried rig's fit set to scale and shift (HelmFit's: points moved to (p - shift) / scale). False when model
// carries none.
inline bool SetFit(std::vector<uint8_t>& model, float scale, const float (&shift)[3]) {
    Carried carried;
    if (!Find(model.data(), model.size(), carried)) {
        return false;
    }

    uint8_t* at = model.data() + model.size() - RIG_FOOTER_SIZE;
    std::memcpy(at + Footer::SCALE_AT, &scale, sizeof(scale));
    std::memcpy(at + Footer::SHIFT_AT, shift, sizeof(shift));
    return true;
}

// rig appended to model under a footer with no fit. False, model unchanged, for an empty rig or a model that already
// carries one.
inline bool Append(std::vector<uint8_t>& model, const std::vector<uint8_t>& rig) {
    Carried carried;
    if (rig.empty() || rig.size() > UINT32_MAX || Find(model.data(), model.size(), carried)) {
        return false;
    }

    model.insert(model.end(), rig.begin(), rig.end());
    size_t footer = model.size();
    model.resize(footer + RIG_FOOTER_SIZE, 0);
    uint8_t* at = model.data() + footer;
    uint32_t size = static_cast<uint32_t>(rig.size());
    float scale = 1.0f;
    std::memcpy(at + Footer::SIZE_AT, &size, sizeof(size));
    std::memcpy(at + Footer::SCALE_AT, &scale, sizeof(scale));
    std::memcpy(at + Footer::MAGIC_AT, Footer::MAGIC, sizeof(Footer::MAGIC));
    return true;
}

}

#endif
