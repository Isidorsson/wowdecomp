#include "Engine/Source/Retail/RetailModel.h"
#include "Engine/Source/Services/ParticleLayers.h"
#include "Tools/Tests/Check.h"
#include "Tools/Tests/M2Builder.h"

using Retail::ConvertedModel;
using Retail::ConvertModel;
using Retail::ModelSources;

constexpr size_t RIBBON_SIZE = 0xB0;
constexpr size_t RIBBON_TEXTURES = 0x14;
constexpr size_t RIBBON_MATERIALS = 0x1C;

// Appends a uint16 list 16-byte aligned; returns where it starts.
static uint32_t AppendList(std::vector<uint8_t>& md20, const std::vector<uint16_t>& values) {
    md20.resize((md20.size() + 15) & ~size_t(15), 0);
    uint32_t at = static_cast<uint32_t>(md20.size());
    for (uint16_t value : values) {
        md20.insert(md20.end(), { uint8_t(value), uint8_t(value >> 8) });
    }
    return at;
}

// A ribbon emitter record whose texture and material lists are appended to md20.
static std::vector<uint8_t> Ribbon(std::vector<uint8_t>& md20, const std::vector<uint16_t>& textures, const std::vector<uint16_t>& materials) {
    std::vector<uint8_t> record(RIBBON_SIZE, 0);
    PutU32(record, 0x00, 0xFFFFFFFF);
    PutU32(record, RIBBON_TEXTURES, static_cast<uint32_t>(textures.size()));
    PutU32(record, RIBBON_TEXTURES + 4, AppendList(md20, textures));
    PutU32(record, RIBBON_MATERIALS, static_cast<uint32_t>(materials.size()));
    PutU32(record, RIBBON_MATERIALS + 4, AppendList(md20, materials));
    return record;
}

static std::vector<uint8_t> ModelWithRibbons(const std::vector<std::pair<std::vector<uint16_t>, std::vector<uint16_t>>>& ribbons) {
    std::vector<uint8_t> md20 = MinimalMd20(274);
    std::vector<std::vector<uint8_t>> textures(9, Texture(0));
    AddArray(md20, M2At::TEXTURES, 9, Concat(textures));
    AddArray(md20, M2At::MATERIALS, 3, Concat({ Material(0, 0), Material(0, 0), Material(0x1255, 4) }));
    std::vector<std::vector<uint8_t>> records;
    for (const auto& ribbon : ribbons) {
        records.push_back(Ribbon(md20, ribbon.first, ribbon.second));
    }
    AddArray(md20, M2At::RIBBONS, static_cast<uint32_t>(records.size()), Concat(records));
    return md20;
}

static bool Convert(const std::vector<uint8_t>& md20, ConvertedModel& model) {
    std::string error;
    bool converted = ConvertModel(Md21File(md20), ModelSources(), model, error);
    if (!converted) {
        std::printf("    (%s)\n", error.c_str());
    }
    return converted;
}

static bool Warned(const ConvertedModel& model, const std::string& text) {
    for (const std::string& warning : model.warnings) {
        if (warning.find(text) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// The Voidwing Dragonhawk (6375144) ribbons: textures 6, 7, 8 (a trail with alpha, a noise and an opaque 8x8 grey),
// one additive material. The client draws a pass per texture with the material of the same slot, so the grey drew
// as flat quads with a material read past the list.
TEST(RibbonsKeepOneTexturePerMaterial) {
    ConvertedModel model;

    CHECK(Convert(ModelWithRibbons({ { { 6, 7, 8 }, { 2 } } }), model));
    size_t ribbon = RecordAt(model.m2, M2At::RIBBONS, 0, RIBBON_SIZE);
    CHECK(GetU32(model.m2, ribbon + RIBBON_TEXTURES) == 1);
    CHECK(GetU16(model.m2, GetU32(model.m2, ribbon + RIBBON_TEXTURES + 4)) == 6);
    CHECK(GetU32(model.m2, ribbon + RIBBON_MATERIALS) == 1);
    // Its other two are carried (RibbonsOfThreeTexturesCarryThem): nothing is lost, nothing warned.
    CHECK(!Warned(model, "ribbon emitter"));
}

TEST(RibbonsOfTwoTexturesAndOneMaterialAreWarned) {
    ConvertedModel model;

    CHECK(Convert(ModelWithRibbons({ { { 6, 7 }, { 2 } } }), model));
    size_t ribbon = RecordAt(model.m2, M2At::RIBBONS, 0, RIBBON_SIZE);
    CHECK(GetU32(model.m2, ribbon + RIBBON_TEXTURES) == 1);
    CHECK(Warned(model, "ribbon emitter 0: draws texture 6 only; textures 7 have no material"));
}

// The carried ribbon records after the model's ribbon records, or null.
static const uint8_t* RibbonRecords(const ConvertedModel& model) {
    uint32_t count = GetU32(model.m2, M2At::RIBBONS);
    const uint8_t* after = model.m2.data() + GetU32(model.m2, M2At::RIBBONS + 4) + count * RIBBON_SIZE;
    return ParticleLayers::FindRibbonRecords(after, model.m2.data() + model.m2.size(), count);
}

TEST(RibbonsOfThreeTexturesCarryThem) {
    ConvertedModel model;

    CHECK(Convert(ModelWithRibbons({ { { 1, 2 }, { 0, 2 } }, { { 6, 7, 8, 5 }, { 2 } } }), model));
    const uint8_t* records = RibbonRecords(model);
    CHECK(records != nullptr);
    if (!records) {
        return;
    }

    // One record a ribbon, in order: retail's texture count, then its first three textures.
    uint16_t fields[4];
    std::memcpy(fields, records, sizeof(fields));
    CHECK(fields[0] == 2 && fields[1] == 1 && fields[2] == 2 && fields[3] == ParticleLayers::NO_TEXTURE);
    std::memcpy(fields, records + ParticleLayers::RIBBON_RECORD_SIZE, sizeof(fields));
    CHECK(fields[0] == 4 && fields[1] == 6 && fields[2] == 7 && fields[3] == 8);

    uint16_t layers[ParticleLayers::LAYERS] = {};
    CHECK(ParticleLayers::DecodeRibbon(records + ParticleLayers::RIBBON_RECORD_SIZE, 1, layers) && layers[0] == 7 && layers[1] == 8);
    // The moved records are the ribbons as converted: the first keeps both textures, the second its first.
    CHECK(GetU32(model.m2, RecordAt(model.m2, M2At::RIBBONS, 0, RIBBON_SIZE) + RIBBON_TEXTURES) == 2);
    size_t second = RecordAt(model.m2, M2At::RIBBONS, 1, RIBBON_SIZE);
    CHECK(GetU32(model.m2, second + RIBBON_TEXTURES) == 1);
    CHECK(GetU16(model.m2, GetU32(model.m2, second + RIBBON_TEXTURES + 4)) == 6);
}

// A ribbon of a material a texture beside a cut one keeps its passes: its carried record does not draw it combined.
TEST(UncutRibbonsBesideACutOneAreNotDrawnCombined) {
    ConvertedModel model;

    CHECK(Convert(ModelWithRibbons({ { { 6, 7, 8 }, { 0, 1, 2 } }, { { 6, 7, 8 }, { 2 } } }), model));
    const uint8_t* records = RibbonRecords(model);
    CHECK(records != nullptr);
    if (!records) {
        return;
    }

    uint16_t layers[ParticleLayers::LAYERS] = {};
    uint32_t kept = GetU32(model.m2, RecordAt(model.m2, M2At::RIBBONS, 0, RIBBON_SIZE) + RIBBON_TEXTURES);
    CHECK(kept == 3);
    CHECK(!ParticleLayers::DecodeRibbon(records, kept, layers));
    kept = GetU32(model.m2, RecordAt(model.m2, M2At::RIBBONS, 1, RIBBON_SIZE) + RIBBON_TEXTURES);
    CHECK(ParticleLayers::DecodeRibbon(records + ParticleLayers::RIBBON_RECORD_SIZE, kept, layers));
}

TEST(RibbonsOfFewerTexturesCarryNone) {
    ConvertedModel model;

    CHECK(Convert(ModelWithRibbons({ { { 6, 7 }, { 2 } }, { { 1, 2 }, { 0, 2 } } }), model));
    CHECK(RibbonRecords(model) == nullptr);
}

TEST(RibbonsWithAMaterialPerTextureAreKept) {
    ConvertedModel model;

    CHECK(Convert(ModelWithRibbons({ { { 1, 2 }, { 0, 2 } } }), model));
    size_t ribbon = RecordAt(model.m2, M2At::RIBBONS, 0, RIBBON_SIZE);
    CHECK(GetU32(model.m2, ribbon + RIBBON_TEXTURES) == 2);
    CHECK(!Warned(model, "ribbon emitter"));
}
