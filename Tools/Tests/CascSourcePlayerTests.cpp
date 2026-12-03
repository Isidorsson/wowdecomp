#include <algorithm>
#include <string>
#include "Engine/Source/Retail/CascSource.h"
#include "Engine/Source/Retail/RetailPlayerBody.h"
#include "Tools/Tests/Check.h"
#include "Tools/Tests/SeedFixtures.h"

// Whether a race draws on its retail body (CascSource::PlayerBodyDraws): human males on the fixture's retail body, with
// two skin colours, on a source whose storage never opens.

namespace {

constexpr uint32_t HUMAN_DISPLAY = 70100;
constexpr uint32_t HUMAN_MALE_MODEL = 1;   // ChrModel.
constexpr uint32_t HUMAN_LAYOUT = 103;
constexpr uint32_t SKIN_OPTION = 9;        // The human male Skin Color (RetailPlayerLook.cpp).
constexpr uint32_t DEFAULT_SKIN = 5100000;
constexpr uint32_t OTHER_SKIN = 5100001;

}

static std::vector<uint8_t> Zeroed(uint32_t layout, size_t columns, const std::vector<std::pair<uint32_t, std::map<size_t, uint32_t>>>& rows) {
    std::vector<Db2Row> out;
    for (const auto& [id, set] : rows) {
        std::vector<uint32_t> values(columns, 0);
        for (const auto& [column, value] : set) {
            values[column] = value;
        }
        out.push_back({ id, values });
    }
    return PlainTable(layout, std::vector<uint32_t>(columns, 1), out).bytes;
}

static void AddHumanLook(RetailWorld& world) {
    AddTable(world, Retail::CHR_CUSTOMIZATION_OPTION_FDID, Zeroed(Retail::CHR_CUSTOMIZATION_OPTION_LAYOUT, 13, { { SKIN_OPTION, { { 4, HUMAN_MALE_MODEL } } } }));
    AddTable(world, Retail::CHR_CUSTOMIZATION_REQ_FDID, PlainTable(Retail::CHR_CUSTOMIZATION_REQ_LAYOUT, { 1, 1, 1, 1, 1, 1, 1, 1, 2 }, {}).bytes);
    AddTable(world, Retail::CHR_CUSTOMIZATION_CHOICE_FDID, Zeroed(Retail::CHR_CUSTOMIZATION_CHOICE_LAYOUT, 11,
        { { 1, { { 2, SKIN_OPTION } } }, { 2, { { 2, SKIN_OPTION }, { 5, 1 } } } }));
    AddTable(world, Retail::CHR_CUSTOMIZATION_ELEMENT_FDID, Zeroed(Retail::CHR_CUSTOMIZATION_ELEMENT_LAYOUT, 13,
        { { 1, { { 0, 1 }, { 4, 11 } } }, { 2, { { 0, 2 }, { 4, 12 } } } }));
    AddTable(world, Retail::CHR_CUSTOMIZATION_MATERIAL_FDID, PlainTable(Retail::CHR_CUSTOMIZATION_MATERIAL_LAYOUT, { 1, 1 }, { { 11, { 1, 81 } }, { 12, { 1, 82 } } }).bytes);
    AddTable(world, Retail::TEXTURE_FILE_DATA_FDID, TextureFiles({ { DEFAULT_SKIN, 0, 81 }, { OTHER_SKIN, 0, 82 } }).bytes);
    world.files[DEFAULT_SKIN] = Blob("BLP2", DEFAULT_SKIN);
    world.files[OTHER_SKIN] = Blob("BLP2", OTHER_SKIN);
}

static RetailWorld HumanWorld() {
    RetailWorld world = BuildWorld();
    AddHumanLook(world);
    AddTable(world, Retail::CREATURE_MODEL_DATA_FDID, CreatureModels({ { BODY_MODEL_ROW, BODY_MODEL } }).bytes);
    AddTable(world, Retail::CREATURE_DISPLAY_INFO_FDID, CreatureDisplays({ { HUMAN_DISPLAY, BODY_MODEL_ROW, {} } }).bytes);
    AddTable(world, Retail::CHR_RACES_FDID, PlainTable(Retail::CHR_RACES_LAYOUT, { 1, 1, 1 }, { { HUMAN, { 0, 0, 0 } } }).bytes);
    AddTable(world, Retail::CHR_RACE_X_CHR_MODEL_FDID,
        PlainTable(Retail::CHR_RACE_X_CHR_MODEL_LAYOUT, { 1, 1, 1, 1 }, { { 1, { HUMAN, HUMAN_MALE_MODEL, MALE, 0 } } }, { HUMAN }).bytes);
    AddTable(world, Retail::CHR_MODEL_FDID,
        PlainTable(Retail::CHR_MODEL_LAYOUT, { 1, 1, 1, 1, 1, 1 }, { { HUMAN_MALE_MODEL, { 0, 0, 1, MALE, HUMAN_DISPLAY, HUMAN_LAYOUT } } }).bytes);
    AddTable(world, Retail::CHAR_COMPONENT_TEXTURE_SECTIONS_FDID,
        PlainTable(Retail::CHAR_COMPONENT_TEXTURE_SECTIONS_LAYOUT, { 1, 1, 1, 1, 1, 1, 1 }, {}).bytes);
    AddTable(world, Retail::CHR_MODEL_MATERIAL_FDID, PlainTable(Retail::CHR_MODEL_MATERIAL_LAYOUT, { 1, 1, 1, 1, 1, 1, 1 }, {}).bytes);
    return world;
}

struct Drawn {
    bool draws = false;
    int opens = 0;
    std::string error;
};

static Drawn DrawsWithout(uint32_t missing, const char* name) {
    RetailWorld world = HumanWorld();
    world.files.erase(missing);
    LocalSource local;
    Drawn drawn;
    CHECK(Configure(local, name) && Install(local, world));
    local.source.SetStorageOpener([&drawn](std::string& error) -> void* {
        drawn.opens++;
        error = "offline";
        return nullptr;
    });
    drawn.draws = local.source.PlayerBodyDraws(HUMAN, MALE, drawn.error);
    return drawn;
}

TEST(PlayerBodyDrawsWhenEveryTextureIsHeldWithoutTheStorage) {
    Drawn drawn = DrawsWithout(0, "player-body-full");
    CHECK(drawn.draws);
    CHECK(drawn.opens == 0);
}

TEST(PlayerBodyDoesNotDrawWhenATextureOfAnyLookIsMissing) {
    CHECK(!DrawsWithout(DEFAULT_SKIN, "player-body-no-default").draws);
    Drawn drawn = DrawsWithout(OTHER_SKIN, "player-body-no-other");
    CHECK(!drawn.draws);
    CHECK(drawn.error.find("offline") != std::string::npos);
}

TEST(PlayerBodyDoesNotDrawWithoutItsModelOrSkin) {
    Drawn drawn = DrawsWithout(BODY_MODEL, "player-body-no-model");
    CHECK(!drawn.draws);
    CHECK(drawn.error.find("body") != std::string::npos);
    CHECK(!DrawsWithout(BODY_SKIN, "player-body-no-skin").draws);
}

TEST(PlayerBodyDoesNotDrawWithoutItsTables) {
    CHECK(!DrawsWithout(Retail::CHR_CUSTOMIZATION_OPTION_FDID, "player-body-no-options").draws);
}

// Files 1 and 2 are held; what else reads is the test's.
static bool CanBeHad(const std::vector<uint32_t>& files, const std::vector<uint32_t>& readable, int& reads) {
    Retail::FileAccess access;
    access.held = [](uint32_t file) { return file <= 2; };
    access.read = [&](uint32_t file, std::string& error) {
        reads++;
        error = "file " + std::to_string(file);
        return std::find(readable.begin(), readable.end(), file) != readable.end();
    };
    std::string error;
    return Retail::FilesCanBeHad(files, access, error);
}

TEST(FilesCanBeHadAsksTheStorageOnlyUntilItServesOne) {
    int reads = 0;
    CHECK(CanBeHad({ 1, 2 }, {}, reads) && reads == 0);
    CHECK(CanBeHad({ 1, 3, 4, 5 }, { 3, 4, 5 }, reads) && reads == 1);
    reads = 0;
    CHECK(CanBeHad({ 1, 3, 4, 5 }, { 4 }, reads) && reads == 2);
}

TEST(FilesCanNotBeHadFromAStorageThatServesNone) {
    int reads = 0;
    CHECK(!CanBeHad({ 1, 3 }, {}, reads) && reads == 1);
    reads = 0;
    CHECK(!CanBeHad({ 3, 4, 5, 6, 7 }, { 7 }, reads) && reads == 3);
}
