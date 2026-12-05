#include "Engine/Source/Model2/M2Rig.h"
#include "Tools/Tests/Check.h"
#include <algorithm>
#include <cstring>

// A converted model's physics rig rides after its data under a footer found from the file's end.

static const std::vector<uint8_t> MODEL = { 'M', 'D', '2', '0', 1, 2, 3, 4 };
static const std::vector<uint8_t> RIG = { 'S', 'Y', 'H', 'P', 6, 0, 9, 9, 9 };

TEST(RigAppendedIsFoundWhole) {
    std::vector<uint8_t> model = MODEL;
    M2Rig::Carried carried;

    CHECK(M2Rig::Append(model, RIG));
    CHECK(model.size() == MODEL.size() + RIG.size() + M2Rig::RIG_FOOTER_SIZE);
    CHECK(std::equal(MODEL.begin(), MODEL.end(), model.begin()));
    CHECK(M2Rig::Find(model.data(), model.size(), carried));
    CHECK(std::vector<uint8_t>(carried.bytes, carried.bytes + carried.size) == RIG);
    CHECK(carried.scale == 1.0f && carried.shift[0] == 0.0f && carried.shift[1] == 0.0f && carried.shift[2] == 0.0f);
}

TEST(RigFitIsKeptInTheFooter) {
    std::vector<uint8_t> model = MODEL;
    const float shift[3] = { 0.25f, 0.0f, -0.5f };
    M2Rig::Carried carried;

    CHECK(M2Rig::Append(model, RIG) && M2Rig::SetFit(model, 0.8f, shift));
    CHECK(M2Rig::Find(model.data(), model.size(), carried));
    CHECK(carried.scale == 0.8f && carried.shift[0] == 0.25f && carried.shift[2] == -0.5f);
    CHECK(std::vector<uint8_t>(carried.bytes, carried.bytes + carried.size) == RIG);
}

TEST(ModelWithoutRigCarriesNone) {
    std::vector<uint8_t> model = MODEL;
    const float shift[3] = {};
    M2Rig::Carried carried;

    CHECK(!M2Rig::Find(model.data(), model.size(), carried));
    CHECK(!M2Rig::Find(nullptr, 0, carried));
    CHECK(!M2Rig::SetFit(model, 2.0f, shift) && model == MODEL);
    CHECK(!M2Rig::Append(model, {}) && model == MODEL);
}

TEST(RigIsAppendedOnce) {
    std::vector<uint8_t> model = MODEL;

    CHECK(M2Rig::Append(model, RIG));
    std::vector<uint8_t> once = model;
    CHECK(!M2Rig::Append(model, RIG) && model == once);
}

TEST(FooterWhoseRigOverrunsTheFileIsRefused) {
    std::vector<uint8_t> model = MODEL;
    M2Rig::Carried carried;
    CHECK(M2Rig::Append(model, RIG));

    uint32_t huge = 0xFFFFu;
    std::memcpy(model.data() + model.size() - M2Rig::RIG_FOOTER_SIZE, &huge, sizeof(huge));
    CHECK(!M2Rig::Find(model.data(), model.size(), carried));

    std::vector<uint8_t> zeroScale = MODEL;
    const float shift[3] = {};
    CHECK(M2Rig::Append(zeroScale, RIG) && M2Rig::SetFit(zeroScale, 0.0f, shift));
    CHECK(!M2Rig::Find(zeroScale.data(), zeroScale.size(), carried));
}
