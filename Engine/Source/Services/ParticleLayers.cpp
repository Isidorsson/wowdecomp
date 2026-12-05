#include "Engine/Source/Services/ParticleLayers.h"

#include <cmath>
#include <cstring>

namespace ParticleLayers {

namespace {

constexpr float SCALE_ONE = 32.0f;     // the scale's fixed point: 5 fraction bits
constexpr float SCROLL_ONE = 512.0f;   // the scroll's: 9 fraction bits
constexpr uint16_t SCROLL_SIGN = 0x8000;
constexpr uint32_t TEXTURE_BITS = 5;
constexpr uint16_t TEXTURE_MASK = 0x1F;
constexpr float COMBINE_BASE = 2.0f;   // particle_3colortex_3alphatex's factors, x4 when their bit is set
constexpr float COMBINE_X4 = 4.0f;

template <class T>
T Read(const uint8_t* at) {
    T value;
    std::memcpy(&value, at, sizeof(value));
    return value;
}

float Scroll(uint16_t value) {
    return (value & SCROLL_SIGN ? -1.0f : 1.0f) * static_cast<float>(value & ~SCROLL_SIGN) / SCROLL_ONE;
}

// The first record of a block of magic and count records of size, as FindRecords.
const uint8_t* FindBlock(const uint8_t* after, const uint8_t* end, const char (&magic)[4], uint32_t count, size_t size) {
    if (!after || !end || end < after || static_cast<size_t>(end - after) < HEADER_SIZE || std::memcmp(after, magic, sizeof(magic)) != 0 ||
        Read<uint32_t>(after + sizeof(magic)) != count) {
        return nullptr;
    }

    const uint8_t* records = after + HEADER_SIZE;
    return static_cast<size_t>(end - records) / size >= count ? records : nullptr;
}

// A number in [0, 1) drawn from a particle's seed and a draw number.
float Draw01(uint32_t seed, uint32_t n) {
    uint32_t h = seed * 0x9E3779B1u + n * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return static_cast<float>(h >> 8) / 16777216.0f;
}

}

const uint8_t* FindRecords(const uint8_t* after, const uint8_t* end, uint32_t count) {
    return FindBlock(after, end, MAGIC, count, RECORD_SIZE);
}

const uint8_t* FindRibbonRecords(const uint8_t* after, const uint8_t* end, uint32_t count) {
    return FindBlock(after, end, RIBBON_MAGIC, count, RIBBON_RECORD_SIZE);
}

bool DecodeRibbon(const uint8_t* record, uint32_t kept, uint16_t (&textures)[LAYERS]) {
    if (!record || Read<uint16_t>(record) < RIBBON_TEXTURES || kept >= Read<uint16_t>(record)) {
        return false;
    }

    for (uint32_t k = 0; k < LAYERS; k++) {
        textures[k] = Read<uint16_t>(record + 2 * (k + 2));
    }
    return true;
}

bool Decode(const uint8_t* record, Layers& out) {
    if (!record) {
        return false;
    }

    uint32_t flags = Read<uint32_t>(record + RecordAt::FLAGS);
    if (!(flags & MULTI_TEXTURE)) {
        return false;
    }

    uint16_t texture = Read<uint16_t>(record + RecordAt::TEXTURE);
    const uint8_t* scroll = record + RecordAt::SCROLL;

    for (uint32_t k = 0; k < LAYERS; k++) {
        out.textures[k] = (texture >> (TEXTURE_BITS * (k + 1))) & TEXTURE_MASK;
        out.scale[k] = static_cast<float>(static_cast<int8_t>(record[RecordAt::SCALE + k])) / SCALE_ONE;

        for (uint32_t axis = 0; axis < 2; axis++) {
            out.drift[k][axis] = Scroll(Read<uint16_t>(scroll + 4 * k + 2 * axis));
            out.spread[k][axis] = Scroll(Read<uint16_t>(scroll + 8 + 4 * k + 2 * axis));
        }
    }

    bool thirdColours = flags & THIRD_COLOURS;
    out.combine[0] = thirdColours ? COMBINE_X4 : COMBINE_BASE;
    out.combine[1] = flags & MODULATE_X4 ? COMBINE_X4 : COMBINE_BASE;
    out.combine[2] = thirdColours ? 1.0f : 0.0f;
    out.combine[3] = 0.0f;
    return true;
}

void Offsets(const Layers& layers, uint32_t seed, float age, float (&offset)[LAYERS][2]) {
    for (uint32_t k = 0; k < LAYERS; k++) {
        for (uint32_t axis = 0; axis < 2; axis++) {
            uint32_t n = 4 * k + 2 * axis;
            float speed = layers.drift[k][axis] + layers.spread[k][axis] * (2.0f * Draw01(seed, n + 1) - 1.0f);
            float at = Draw01(seed, n) + speed * age;
            offset[k][axis] = at - std::floor(at);
        }
    }
}

void Coords(const Layers& layers, const float (&offset)[LAYERS][2], Quad& quad) {
    uint32_t vertices = quad.vertices < Quad::MOST ? quad.vertices : Quad::MOST;
    float lo[2] = { 1e30f, 1e30f };
    float hi[2] = { -1e30f, -1e30f };

    for (uint32_t v = 0; v < vertices; v++) {
        for (uint32_t axis = 0; axis < 2; axis++) {
            lo[axis] = std::fmin(lo[axis], quad.uv[v][axis]);
            hi[axis] = std::fmax(hi[axis], quad.uv[v][axis]);
        }
    }

    for (uint32_t v = 0; v < vertices; v++) {
        for (uint32_t axis = 0; axis < 2; axis++) {
            float corner = hi[axis] > lo[axis] ? (quad.uv[v][axis] - lo[axis]) / (hi[axis] - lo[axis]) : 0.0f;
            quad.second[v][axis] = corner * layers.scale[0] + offset[0][axis];
            quad.third[v][axis] = corner * layers.scale[1] + offset[1][axis];
        }
    }
}

}
