#include <cmath>
#include <cstring>
#include <vector>
#include "Engine/Source/Services/ParticleLayers.h"
#include "Tools/Tests/Check.h"

// A retail emitter's second and third textures: the carried records, what they say, and each particle's layer
// coordinates.

using namespace ParticleLayers;

static bool Near(float value, float expected) {
    return std::fabs(value - expected) < 1e-4f;
}

static std::vector<uint8_t> Record(uint32_t flags, uint16_t texture, int8_t scale0, int8_t scale1, const uint16_t (&scroll)[8]) {
    std::vector<uint8_t> record(RECORD_SIZE, 0);
    std::memcpy(record.data() + RecordAt::FLAGS, &flags, 4);
    std::memcpy(record.data() + RecordAt::TEXTURE, &texture, 2);
    record[RecordAt::SCALE] = static_cast<uint8_t>(scale0);
    record[RecordAt::SCALE + 1] = static_cast<uint8_t>(scale1);
    std::memcpy(record.data() + RecordAt::SCROLL, scroll, RecordAt::SCROLL_SIZE);
    return record;
}

static std::vector<uint8_t> Block(uint32_t count, const std::vector<uint8_t>& records) {
    std::vector<uint8_t> block(MAGIC, MAGIC + 4);
    block.resize(HEADER_SIZE);
    std::memcpy(block.data() + 4, &count, 4);
    block.insert(block.end(), records.begin(), records.end());
    return block;
}

static constexpr uint16_t NO_SCROLL[8] = {};
static constexpr uint16_t TEXTURES_3_5_6 = 3 | (5 << 5) | (6 << 10);

TEST(particle_layers_are_found_after_the_records) {
    std::vector<uint8_t> records = Record(MULTI_TEXTURE, TEXTURES_3_5_6, 32, 32, NO_SCROLL);
    std::vector<uint8_t> block = Block(1, records);
    const uint8_t* end = block.data() + block.size();

    CHECK(FindRecords(block.data(), end, 1) == block.data() + HEADER_SIZE);
    CHECK(FindRecords(block.data(), end, 2) == nullptr);
    CHECK(FindRecords(block.data(), end - 1, 1) == nullptr);
    block[0] = 'X';
    CHECK(FindRecords(block.data(), end, 1) == nullptr);
    CHECK(FindRecords(nullptr, end, 1) == nullptr);
}

TEST(particle_layers_decode_the_second_and_third_textures) {
    const uint16_t scroll[8] = { 0x0200, 0x8002, 0, 0x0100, 0x0080, 0, 0, 0 };
    std::vector<uint8_t> record = Record(MULTI_TEXTURE, TEXTURES_3_5_6, 32, -16, scroll);
    Layers layers;

    CHECK(Decode(record.data(), layers));
    CHECK(layers.textures[0] == 5 && layers.textures[1] == 6);
    CHECK(Near(layers.scale[0], 1.0f) && Near(layers.scale[1], -0.5f));
    // Fixed point 6.9 with a sign bit: the first layer's drift, then the second's; the spreads after.
    CHECK(Near(layers.drift[0][0], 1.0f) && Near(layers.drift[0][1], -2.0f / 512.0f));
    CHECK(Near(layers.drift[1][0], 0.0f) && Near(layers.drift[1][1], 0.5f));
    CHECK(Near(layers.spread[0][0], 0.25f) && Near(layers.spread[1][1], 0.0f));
}

TEST(particle_layers_skip_an_emitter_of_one_texture) {
    std::vector<uint8_t> record = Record(0x10, TEXTURES_3_5_6, 32, 32, NO_SCROLL);
    Layers layers;

    CHECK(!Decode(record.data(), layers));
    CHECK(!Decode(nullptr, layers));
}

TEST(particle_layers_combine_by_the_flags) {
    Layers plain;
    Layers third;
    Layers x4;
    CHECK(Decode(Record(MULTI_TEXTURE, TEXTURES_3_5_6, 32, 32, NO_SCROLL).data(), plain));
    CHECK(Decode(Record(MULTI_TEXTURE | THIRD_COLOURS, TEXTURES_3_5_6, 32, 32, NO_SCROLL).data(), third));
    CHECK(Decode(Record(MULTI_TEXTURE | MODULATE_X4, TEXTURES_3_5_6, 32, 32, NO_SCROLL).data(), x4));

    CHECK(plain.combine[0] == 2.0f && plain.combine[1] == 2.0f && plain.combine[2] == 0.0f && plain.combine[3] == 0.0f);
    CHECK(third.combine[0] == 4.0f && third.combine[1] == 2.0f && third.combine[2] == 1.0f);
    CHECK(x4.combine[0] == 2.0f && x4.combine[1] == 4.0f && x4.combine[2] == 0.0f);
}

TEST(particle_layer_offsets_stay_within_one_and_repeat_for_a_particle) {
    const uint16_t scroll[8] = { 0x0300, 0x0100, 0x0080, 0x8100, 0x0100, 0x0100, 0x0100, 0x0100 };
    Layers layers;
    CHECK(Decode(Record(MULTI_TEXTURE, TEXTURES_3_5_6, 32, 32, scroll).data(), layers));
    float a[LAYERS][2];
    float b[LAYERS][2];
    float other[LAYERS][2];

    Offsets(layers, 17, 3.7f, a);
    Offsets(layers, 17, 3.7f, b);
    Offsets(layers, 18, 3.7f, other);

    bool differs = false;
    for (uint32_t k = 0; k < LAYERS; k++) {
        for (uint32_t c = 0; c < 2; c++) {
            CHECK(a[k][c] >= 0.0f && a[k][c] < 1.0f);
            CHECK(a[k][c] == b[k][c]);
            differs = differs || a[k][c] != other[k][c];
        }
    }
    CHECK(differs);
}

TEST(particle_layer_offsets_drift_with_age) {
    // A drift of 0.25 a second along u for the first layer, no spread.
    const uint16_t scroll[8] = { 0x0080, 0, 0, 0, 0, 0, 0, 0 };
    Layers layers;
    CHECK(Decode(Record(MULTI_TEXTURE, TEXTURES_3_5_6, 32, 32, scroll).data(), layers));
    float young[LAYERS][2];
    float old[LAYERS][2];

    Offsets(layers, 5, 0.0f, young);
    Offsets(layers, 5, 1.0f, old);

    float moved = old[0][0] - young[0][0];
    CHECK(Near(moved - std::floor(moved), 0.25f));
    CHECK(Near(old[0][1], young[0][1]) && Near(old[1][0], young[1][0]));
}

TEST(particle_layer_coords_scale_the_corner_and_add_the_offset) {
    const uint16_t none[8] = {};
    Layers layers;
    CHECK(Decode(Record(MULTI_TEXTURE, TEXTURES_3_5_6, 64, 16, none).data(), layers));  // scales 2 and 0.5
    const float offset[LAYERS][2] = { { 0.25f, 0.5f }, { 0.0f, 0.75f } };
    // An atlas cell from (0.5, 0.25) to (0.75, 0.5), its corners in the client's order.
    Quad quad = { 4, { { 0.5f, 0.25f }, { 0.5f, 0.5f }, { 0.75f, 0.25f }, { 0.75f, 0.5f } } };

    Coords(layers, offset, quad);

    CHECK(Near(quad.second[0][0], 0.25f) && Near(quad.second[0][1], 0.5f));
    CHECK(Near(quad.second[3][0], 2.25f) && Near(quad.second[3][1], 2.5f));
    CHECK(Near(quad.third[1][0], 0.0f) && Near(quad.third[1][1], 1.25f));
    CHECK(Near(quad.third[2][0], 0.5f) && Near(quad.third[2][1], 0.75f));
}

TEST(particle_layer_coords_of_a_flat_quad_take_its_offset) {
    const uint16_t none[8] = {};
    Layers layers;
    CHECK(Decode(Record(MULTI_TEXTURE, TEXTURES_3_5_6, 32, 32, none).data(), layers));
    const float offset[LAYERS][2] = { { 0.25f, 0.5f }, { 0.125f, 0.0f } };
    Quad quad = { 2, { { 0.3f, 0.3f }, { 0.3f, 0.3f } } };

    Coords(layers, offset, quad);

    CHECK(Near(quad.second[1][0], 0.25f) && Near(quad.second[1][1], 0.5f));
    CHECK(Near(quad.third[0][0], 0.125f));
}

static std::vector<uint8_t> RibbonBlock(const std::vector<std::vector<uint16_t>>& ribbons) {
    std::vector<uint8_t> block(RIBBON_MAGIC, RIBBON_MAGIC + 4);
    block.resize(HEADER_SIZE);
    uint32_t count = static_cast<uint32_t>(ribbons.size());
    std::memcpy(block.data() + 4, &count, 4);
    for (const std::vector<uint16_t>& fields : ribbons) {
        size_t at = block.size();
        block.resize(at + RIBBON_RECORD_SIZE);
        std::memcpy(block.data() + at, fields.data(), RIBBON_RECORD_SIZE);
    }
    return block;
}

TEST(ribbon_layers_are_found_after_the_records) {
    std::vector<uint8_t> block = RibbonBlock({ { 3, 6, 7, 8 } });
    const uint8_t* end = block.data() + block.size();

    CHECK(FindRibbonRecords(block.data(), end, 1) == block.data() + HEADER_SIZE);
    CHECK(FindRibbonRecords(block.data(), end, 2) == nullptr);
    CHECK(FindRibbonRecords(block.data(), end - 1, 1) == nullptr);
    // A particle block is not a ribbon block.
    std::vector<uint8_t> particles = Block(1, Record(MULTI_TEXTURE, TEXTURES_3_5_6, 32, 32, NO_SCROLL));
    CHECK(FindRibbonRecords(particles.data(), particles.data() + particles.size(), 1) == nullptr);
}

TEST(ribbon_layers_decode_the_second_and_third_textures) {
    std::vector<uint8_t> block = RibbonBlock({ { 4, 6, 7, 8 }, { 2, 1, 2, NO_TEXTURE } });
    const uint8_t* records = block.data() + HEADER_SIZE;
    uint16_t textures[LAYERS] = {};

    // Kept to its first by the converter, the ribbon draws the others combined; kept whole, it draws its own passes.
    CHECK(DecodeRibbon(records, 1, textures) && textures[0] == 7 && textures[1] == 8);
    CHECK(!DecodeRibbon(records, 4, textures));
    CHECK(!DecodeRibbon(records + RIBBON_RECORD_SIZE, 1, textures));
    CHECK(!DecodeRibbon(nullptr, 1, textures));
}
