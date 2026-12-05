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
// * A ribbon's textures. The converter cuts a retail ribbon's textures to one a material (Retail/RetailRecords.cpp) and,
//   when a ribbon of three or more had fewer materials, moves the ribbon records to the end of the file with a block
//   after them: RIBBON_MAGIC, uint32 count, then one RIBBON_RECORD_SIZE record a ribbon: uint16 retail's texture count,
//   then its first three texture indices (NO_TEXTURE past the count). A ribbon of three draws the three in one pass
//   on its one coordinate set, multiplied as retail's gpuribbon program does (RIBBON_COMBINE).
//
// Not confirmed, taken from upstream's reading of the fields' names (retail's code is not available): the scale is
// fixed point of 5 fraction bits; the scroll values are fixed point 6.9 with a sign bit, a drift per second of
// mid + range * (-1..1) drawn per particle; THIRD_COLOURS and MODULATE_X4 are the combine's two bits. A ribbon's three
// textures read its one coordinate set unchanged (retail scales and offsets each by a row of its own, made on the CPU).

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

constexpr char RIBBON_MAGIC[4] = { 'R', 'B', 'N', '1' };
constexpr size_t RIBBON_RECORD_SIZE = 8;  // uint16 texture count, uint16 textures[3]
constexpr uint16_t NO_TEXTURE = 0xFFFF;
constexpr uint32_t RIBBON_TEXTURES = 3;   // retail's ribbon combine takes three
// gpuribbon's (not confirmed: upstream's reading of its permutations 2 and 3): the three textures' colours multiplied,
// x4; their alphas too, x4.
constexpr float RIBBON_COMBINE[4] = { 4.0f, 4.0f, 1.0f, 0.0f };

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

// The first ribbon record of the block that starts at after (the end of a model's count ribbon records), as FindRecords.
const uint8_t* FindRibbonRecords(const uint8_t* after, const uint8_t* end, uint32_t count);

// A ribbon record's second and third textures, for a ribbon the model now lists kept textures of; false when it had
// fewer than three, or keeps them all (it was not cut: its own passes draw them).
bool DecodeRibbon(const uint8_t* record, uint32_t kept, uint16_t (&textures)[LAYERS]);

// Each layer's offset (u, v) in [0, 1) for a particle of the seed and age (seconds).
void Offsets(const Layers& layers, uint32_t seed, float age, float (&offset)[LAYERS][2]);

// The quad's layer coordinates: its corner (0 to 1 over the extent of its first coordinates) times each layer's scale,
// plus the layer's offset.
void Coords(const Layers& layers, const float (&offset)[LAYERS][2], Quad& quad);

}

#endif
