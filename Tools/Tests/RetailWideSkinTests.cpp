#include "Engine/Source/Retail/RetailModel.h"
#include "Tools/Tests/Check.h"
#include "Tools/Tests/M2Builder.h"
#include <algorithm>
#include <map>

using Retail::ConvertedModel;

// Retail skins past 65,535 corners name the high half of a submesh's first index in Level. The client reads it
// (M2SkinSectionIndexStart) and draws such skins from 32-bit index pools, so the converter keeps them whole.

namespace SectionAt {
    constexpr size_t ID = 0x00;
    constexpr size_t LEVEL = 0x02;
    constexpr size_t INDEX_START = 0x08;
    constexpr size_t INDEX_COUNT = 0x0A;
}

constexpr uint16_t FIRST_ID = 100;
constexpr uint16_t GAP = 0xEEEE;
constexpr uint32_t VIEW_SKIN = 7000;
constexpr uint32_t FIRST_LOD = 7001;

struct Range {
    uint32_t start;
    uint16_t count;
};

static uint16_t Field(const std::vector<uint8_t>& skin, uint32_t section, size_t field) {
    return GetU16(skin, RecordAt(skin, SkinAt::SECTIONS, section, 0x30) + field);
}

static uint32_t Start(const std::vector<uint8_t>& skin, uint32_t section) {
    return uint32_t(Field(skin, section, SectionAt::LEVEL)) << 16 | Field(skin, section, SectionAt::INDEX_START);
}

// The indices of a submesh's range, Level included.
static std::vector<uint16_t> RangeOf(const std::vector<uint8_t>& skin, uint32_t section) {
    std::vector<uint16_t> indices = U16sAt(skin, SkinAt::INDICES);
    uint32_t start = Start(skin, section);
    uint32_t end = std::min<uint32_t>(start + Field(skin, section, SectionAt::INDEX_COUNT), static_cast<uint32_t>(indices.size()));
    return start < end ? std::vector<uint16_t>(indices.begin() + start, indices.begin() + end) : std::vector<uint16_t>();
}

// Submesh s (id FIRST_ID + s) holds ranges[s], each index naming skin vertex s; unused indices are GAP. Every skin
// vertex is model vertex first, and batch s draws submesh s.
static std::vector<uint8_t> LeveledSkin(const std::vector<Range>& ranges, uint32_t first = 0) {
    uint32_t total = 0;
    for (const Range& range : ranges) {
        total = std::max(total, range.start + range.count);
    }

    std::vector<uint8_t> indices(total * 2);
    for (uint32_t i = 0; i < total; i++) {
        PutU16(indices, i * 2, GAP);
    }
    std::vector<uint8_t> sections;
    std::vector<uint8_t> batches;
    std::vector<uint8_t> lookup;
    for (uint16_t s = 0; s < ranges.size(); s++) {
        for (uint32_t i = ranges[s].start; i < ranges[s].start + ranges[s].count; i++) {
            PutU16(indices, i * 2, s);
        }
        std::vector<uint8_t> section = SkinSection(1, 0, 1, ranges[s].count, static_cast<uint16_t>(ranges[s].start >> 16));
        PutU16(section, SectionAt::ID, FIRST_ID + s);
        PutU16(section, SectionAt::INDEX_START, static_cast<uint16_t>(ranges[s].start));
        std::vector<uint8_t> batch = SkinBatch(0, 0, 1);
        PutU16(batch, 0x04, s);
        sections.insert(sections.end(), section.begin(), section.end());
        batches.insert(batches.end(), batch.begin(), batch.end());
        lookup.insert(lookup.end(), { static_cast<uint8_t>(first), static_cast<uint8_t>(first >> 8) });
    }

    std::vector<uint8_t> skin = NewSkin();
    uint32_t count = static_cast<uint32_t>(ranges.size());
    AddArray(skin, SkinAt::VERTICES, count, lookup);
    AddArray(skin, SkinAt::BONE_PROPERTIES, count, std::vector<uint8_t>(count * 4, 0));
    AddArray(skin, SkinAt::INDICES, total, indices);
    AddArray(skin, SkinAt::SECTIONS, count, sections);
    AddArray(skin, SkinAt::BATCHES, count, batches);
    return skin;
}

// A view of 65,535 + 65,535 + 3 corners, which no 16-bit layout of its starts holds.
static std::vector<uint8_t> WideSkin() {
    return LeveledSkin({ { 0, 65535 }, { 65535, 65535 }, { 131070, 3 } });
}

// A model of ten one-bone vertices whose SFID lists the view, then the LOD skins.
static std::vector<uint8_t> ModelWithLods(uint32_t lods) {
    std::vector<uint8_t> md20 = NewMd20();
    AddArray(md20, M2At::SEQUENCES, 1, Sequence(0, 0x20));
    AddArray(md20, M2At::VERTICES, 10, Concat(std::vector<std::vector<uint8_t>>(10, Vertex(255, 0, 0, 0))));
    AddArray(md20, M2At::TEXTURE_COMBOS, 1, Concat({ { 0, 0 } }));
    AddArray(md20, M2At::COORD_COMBOS, 1, Concat({ { 0, 0 } }));
    std::vector<uint32_t> ids = { VIEW_SKIN };
    for (uint32_t l = 0; l < lods; l++) {
        ids.push_back(FIRST_LOD + l);
    }
    return Md21File(md20, { Chunk("SFID", U32s(ids)) });
}

// A LOD skin of one small submesh whose vertices start at first in the model.
static std::vector<uint8_t> LodSkin(uint32_t first) {
    std::vector<uint8_t> skin = LeveledSkin({ { 0, 3 } });
    PutU32(skin, SkinAt::BONE_COUNT_MAX, first);
    return skin;
}

using Files = std::map<uint32_t, std::vector<uint8_t>>;

static Retail::FileReader ReaderOf(const Files& files) {
    return [files](uint32_t id, std::vector<uint8_t>& bytes, std::string& error) {
        auto file = files.find(id);
        if (file == files.end()) {
            error = "no file " + std::to_string(id);
            return false;
        }
        bytes = file->second;
        return true;
    };
}

static ConvertedModel ModelOf(const std::vector<uint8_t>& file, const Files& files) {
    Retail::ModelSources sources;
    sources.read = ReaderOf(files);
    ConvertedModel model;
    std::string error;
    if (!Retail::ConvertModel(file, sources, model, error)) {
        std::printf("    (%s)\n", error.c_str());
    }
    return model;
}

static bool ConvertView(const std::vector<uint8_t>& file, const Files& files, uint32_t view, uint32_t skin, std::vector<uint8_t>& out, std::string& error) {
    return Retail::ConvertSkin({ files.at(skin), file, view, ReaderOf(files) }, out, error);
}

static bool SameSubmeshes(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after) {
    bool same = GetU32(before, SkinAt::SECTIONS) == GetU32(after, SkinAt::SECTIONS) && GetU32(before, SkinAt::INDICES) == GetU32(after, SkinAt::INDICES);
    for (uint32_t s = 0; same && s < GetU32(before, SkinAt::SECTIONS); s++) {
        same = Field(after, s, SectionAt::ID) == FIRST_ID + s && Start(after, s) == Start(before, s) && RangeOf(after, s) == RangeOf(before, s);
    }
    return same;
}

TEST(WideSkinsConvertWithEveryCornerWhereItWas) {
    std::vector<uint8_t> file = ModelWithLods(0);
    Files files = { { VIEW_SKIN, WideSkin() } };
    std::vector<uint8_t> out;
    std::string error;

    CHECK(ConvertView(file, files, 0, VIEW_SKIN, out, error));
    CHECK(SameSubmeshes(files[VIEW_SKIN], out));
    CHECK(Field(out, 2, SectionAt::LEVEL) == 1);
}

TEST(WideSkinsConvertWithoutWarnings) {
    ConvertedModel model = ModelOf(ModelWithLods(0), { { VIEW_SKIN, WideSkin() } });

    CHECK(model.skins == std::vector<uint32_t>({ VIEW_SKIN }));
    CHECK(model.warnings.empty());
}

TEST(WideViewsAreKeptOverLodSkins) {
    std::vector<uint8_t> file = ModelWithLods(2);
    Files files = { { VIEW_SKIN, WideSkin() }, { FIRST_LOD, LodSkin(5) }, { FIRST_LOD + 1, LodSkin(7) } };
    ConvertedModel model = ModelOf(file, files);

    CHECK(model.skins == std::vector<uint32_t>({ VIEW_SKIN }));
    CHECK(GetU32(model.m2, M2At::VIEWS) == 1);
}

// Every view's skin as the model conversion keeps it is the one its own conversion gives.
TEST(ModelsKeepTheSkinsTheirViewsConvertTo) {
    std::vector<uint8_t> file = ModelWithLods(2);
    Files files = { { VIEW_SKIN, WideSkin() }, { FIRST_LOD, LodSkin(5) }, { FIRST_LOD + 1, LodSkin(7) } };
    ConvertedModel model = ModelOf(file, files);
    std::vector<uint8_t> out;
    std::string error;

    CHECK(model.skinBytes.size() == 1);
    CHECK(ConvertView(file, files, 0, VIEW_SKIN, out, error) && model.skinBytes[0] == out);
}
