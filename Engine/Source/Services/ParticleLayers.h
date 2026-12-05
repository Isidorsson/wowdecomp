// SPDX-License-Identifier: GPL-3.0-or-later
// Not in the original: a retail particle emitter's second and third textures, combined with its first as retail
// combines them (ported from wxl-modern-m2 render/MultiTexture.cpp, dev d63e6d52). What this module holds:
//
// * The carried fields. A 3.3.5 emitter record has no room for retail's multi-texture fields, so the converter
//   (Retail/RetailRecords.cpp) writes them after the converted records: MAGIC, uint32 count, then one RECORD_SIZE
//   record an emitter, in the emitters' order: uint32 flags (retail's, every bit), uint16 texture (three 5-bit
//   indices), int8 scale[2] (retail's multiTexScale), then retail's 16 bytes of scroll (multiTexScrollMid[2],
//   multiTexScrollRange[2], each a (u, v) pair of uint16).
// * What a record says (Decode), and each particle's layer coordinates (Offsets, Coords).
//
// Not confirmed, taken from upstream's reading of the fields' names (retail's code is not available): the scale is
// fixed point of 5 fraction bits; the scroll values are fixed point 6.9 with a sign bit, a drift per second of
// mid + range * (-1..1) drawn per particle; THIRD_COLOURS and MODULATE_X4 are the combine's two bits.

#ifndef ENGINE_SOURCE_SERVICES_PARTICLELAYERS_H
#define ENGINE_SOURCE_SERVICES_PARTICLELAYERS_H

#include <cstddef>
#include <cstdint>

namespace ParticleLayers {

constexpr char MAGIC[4] = { 'P', 'L', 'Y', '1' };
constexpr size_t HEADER_SIZE = 8;  // MAGIC, uint32 count
constexpr size_t RECORD_SIZE = 24;

namespace RecordAt {
    constexpr size_t FLAGS = 0;
    constexpr size_t TEXTURE = 4;
    constexpr size_t SCALE = 6;
    constexpr size_t SCROLL = 8;
    constexpr size_t SCROLL_SIZE = 16;
}

constexpr uint32_t MULTI_TEXTURE = 0x10000000;
constexpr uint32_t MODULATE_X4 = 0x20000000;
constexpr uint32_t THIRD_COLOURS = 0x40000000;

constexpr uint32_t LAYERS = 2;  // the second and third textures

// What an emitter of several textures draws with.
struct Layers {
    uint16_t textures[LAYERS];     // the model's texture indices of the second and third textures
    float scale[LAYERS];           // each layer's scale of the quad's corner
    float drift[LAYERS][2];        // each layer's drift (u, v) per second
    float spread[LAYERS][2];       // and how far a particle's drift strays from it
    float combine[4];              // the pixel program's combine row (M2ParticleLayers.h)
};

// One particle's quad (or quads): its vertices' first coordinates in, the layers' out.
struct Quad {
    static constexpr uint32_t MOST = 4;
    uint32_t vertices;
    float uv[MOST][2];
    float second[MOST][2];
    float third[MOST][2];
};

// The first record of the block that starts at after (the end of a model's count converted emitter records), or
// null when none starts there, its count is not count, or it would run past end.
const uint8_t* FindRecords(const uint8_t* after, const uint8_t* end, uint32_t count);

// What record says; false when its emitter is not one of several textures.
bool Decode(const uint8_t* record, Layers& out);

// Each layer's offset (u, v) in [0, 1) for a particle of the seed and age (seconds).
void Offsets(const Layers& layers, uint32_t seed, float age, float (&offset)[LAYERS][2]);

// The quad's layer coordinates: its corner (0 to 1 over the extent of its first coordinates) times each layer's scale,
// plus the layer's offset.
void Coords(const Layers& layers, const float (&offset)[LAYERS][2], Quad& quad);

}

#endif
