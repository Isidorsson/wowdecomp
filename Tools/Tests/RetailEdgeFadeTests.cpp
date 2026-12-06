#include "Engine/Source/Model2/M2EdgeFade.h"
#include "Engine/Source/Model2/M2Rig.h"
#include "Engine/Source/Retail/RetailModel.h"
#include "Tools/Tests/Check.h"
#include "Tools/Tests/M2Builder.h"
#include "Tools/Tests/ShadingFixtures.h"
#include <cstring>

using Retail::ConvertedModel;
using Retail::ConvertModel;
using Retail::ConvertSkin;

// An EDGF record: full opacity's dot product, the fade's start, its exponent, then three floats the fade does not read.
static std::vector<uint8_t> EdgeRecord(float full, float start, float exponent) {
    const float values[6] = { full, start, exponent, 0.0f, 0.0f, 0.0f };
    std::vector<uint8_t> record(sizeof(values));
    std::memcpy(record.data(), values, sizeof(values));
    return record;
}

static bool Converts(const std::vector<uint8_t>& file, const std::vector<uint8_t>& skin, ConvertedModel& model) {
    Retail::ModelSources sources;
    sources.read = [skin](uint32_t, std::vector<uint8_t>& bytes, std::string&) {
        bytes = skin;
        return true;
    };

    std::string error;
    if (!ConvertModel(file, sources, model, error)) {
        std::printf("    (%s)\n", error.c_str());
        return false;
    }
    return true;
}

static M2EdgeFade::Fade CarriedFade(const ConvertedModel& model, uint32_t batch) {
    M2EdgeFade::Carried carried;
    return M2EdgeFade::Find(model.m2.data(), model.m2.size(), carried) ? M2EdgeFade::FadeOf(carried, 0, batch) : M2EdgeFade::Fade();
}

// Effect 3 adds a pass batch after its base, so the fading batches sit one later in the converted skin than in retail's.
TEST(EdgeFadeBatchesCarryTheirRecordOrTheOlderCurve) {
    std::vector<uint8_t> skin = SkinOf({
        SkinBatch(0, 0x8003, 3),
        SkinBatch(0, 0x8015, 2, M2EdgeFade::BATCH_HAS_RECORD),
        SkinBatch(0, 0x8013, 1),
        SkinBatch(0, 0x8019, 1, M2EdgeFade::BATCH_HAS_RECORD),
        SkinBatch(0, 0x8021, 2, M2EdgeFade::BATCH_HAS_RECORD),
    });
    std::vector<uint8_t> edgf = Concat({ EdgeRecord(0.75f, 0.25f, 2.0f), EdgeRecord(1.0f, 0.5f, 3.0f) });
    std::vector<uint8_t> file = ShadedModel({ Chunk("SFID", U32s({ 7001 })), Chunk("EDGF", edgf) });

    ConvertedModel model;
    CHECK(Converts(file, skin, model));

    CHECK(!CarriedFade(model, 0).Fades() && !CarriedFade(model, 1).Fades());

    M2EdgeFade::Fade first = CarriedFade(model, 2);
    CHECK(first.effect == 21 && first.flags == 0 && first.start == 0.25f && first.scale == 2.0f && first.exponent == 2.0f);

    M2EdgeFade::Fade legacy = CarriedFade(model, 3);
    CHECK(legacy.effect == 19 && legacy.flags == M2EdgeFade::LEGACY && legacy.start == M2EdgeFade::LEGACY_START);

    M2EdgeFade::Fade second = CarriedFade(model, 4);
    CHECK(second.effect == 25 && second.start == 0.5f && second.exponent == 3.0f);

    // Past the chunk's records: the last one.
    M2EdgeFade::Fade past = CarriedFade(model, 5);
    CHECK(past.effect == 33 && past.exponent == 3.0f);

    // The served skin is the same bytes, its geosetIndex the submesh index.
    std::vector<uint8_t> served;
    std::string error;
    CHECK(ConvertSkin({ skin, file, 0 }, served, error));
    CHECK(model.skinBytes.size() == 1 && model.skinBytes[0] == served);
    CHECK(GetU16(served, RecordAt(served, SkinAt::BATCHES, 2, BATCH) + 0x06) == 0);
}

TEST(ModelsWithoutEdgeFadesCarryNone) {
    ConvertedModel model;
    CHECK(Converts(ShadedModel({ Chunk("SFID", U32s({ 7001 })) }), SkinOf({ SkinBatch(0, 0x0010, 1) }), model));

    M2EdgeFade::Carried carried;
    CHECK(!M2EdgeFade::Find(model.m2.data(), model.m2.size(), carried));
}

TEST(TheFadesAreFoundBeforeARig) {
    std::vector<uint8_t> model(64, 0);
    M2EdgeFade::Fade fade = M2EdgeFade::LegacyFade(19);
    CHECK(M2EdgeFade::Append(model, { {}, { { 7, fade } } }));
    CHECK(M2Rig::Append(model, std::vector<uint8_t>(32, 1)));

    M2EdgeFade::Carried carried;
    CHECK(M2EdgeFade::Find(model.data(), model.size(), carried));
    CHECK(M2EdgeFade::FadeOf(carried, 1, 7).effect == 19 && !M2EdgeFade::FadeOf(carried, 0, 7).Fades() && !M2EdgeFade::FadeOf(carried, 1, 6).Fades());
    CHECK(!M2EdgeFade::Append(model, { { { 0, fade } } }));
}
