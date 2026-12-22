#include <algorithm>
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include "Engine/Source/Retail/CascSource.h"
#include "Engine/Source/Retail/ConvertedCache.h"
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
constexpr uint32_t SKIN_TARGET = 1;
constexpr uint32_t CUSTOM_ITEM = 999999;   // No retail display: each composing of a skin wearing it warns once.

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

static std::vector<uint8_t> PlainSkin(uint8_t shade) {
    Retail::Image image;
    image.width = image.height = 4;
    image.texels.assign(16, Retail::Texel { shade, shade, shade, 255 });
    return Retail::EncodeRawBlp(image);
}

// A human male whose skin composes: one base layer over a 16x16 layout.
static RetailWorld SkinnedWorld() {
    RetailWorld world = HumanWorld();
    AddTable(world, Retail::CHR_MODEL_MATERIAL_FDID,
        PlainTable(Retail::CHR_MODEL_MATERIAL_LAYOUT, { 1, 1, 1, 1, 1, 1, 1 }, { { 4, { 4, HUMAN_LAYOUT, 1, 16, 16, 0, 0 } } }).bytes);
    AddTable(world, Retail::CHR_MODEL_TEXTURE_LAYER_FDID,
        PlainTable(Retail::CHR_MODEL_TEXTURE_LAYER_LAYOUT, { 1, 1, 1, 1, 1, 1, 1, 1 }, { { 1, { 1, 0, 0, 1, 0xFFFFFFFF, 0, 0, SKIN_TARGET } } }, { HUMAN_LAYOUT }).bytes);
    world.files[DEFAULT_SKIN] = PlainSkin(40);
    world.files[OTHER_SKIN] = PlainSkin(200);
    return world;
}

static Retail::PlayerAppearance Wearing(uint32_t item) {
    Retail::PlayerAppearance player;
    player.race = HUMAN;
    player.sex = MALE;
    player.classId = 1;
    player.worn[1] = item;
    return player;
}

struct SkinSource {
    std::atomic<int> composed { 0 };   // Before the source, whose worker counts until it stops.
    LocalSource local;

    explicit SkinSource(const char* name) {
        CHECK(Configure(this->local, name) && Install(this->local, SkinnedWorld()));
        this->local.source.SetWarningSink([this](const std::string& warning) {
            this->composed += warning.find("is not retail's, left out") != std::string::npos;
        });
    }

    std::vector<uint8_t> Read(const Retail::PlayerAppearance& player) {
        std::vector<uint8_t> bytes;
        std::string error;
        CHECK(this->local.source.Read(("Textures\\BakedNpcTextures\\" + Retail::PlayerSkinName(player)).c_str(), bytes, error));
        return bytes;
    }

    bool WaitComposed(int count) {
        for (int tries = 0; tries < 500 && this->composed < count; tries++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return this->composed == count;
    }
};

TEST(PlayerSkinIsComposedOnce) {
    SkinSource skins("player-skin-once");
    std::vector<uint8_t> first = skins.Read(Wearing(CUSTOM_ITEM));
    CHECK(!first.empty() && skins.Read(Wearing(CUSTOM_ITEM)) == first);
    CHECK(skins.composed == 1);
}

TEST(PrefetchedPlayersReadTheSkinTheWorkerComposed) {
    SkinSource drawn("player-skin-drawn");
    SkinSource prefetched("player-skin-prefetched");
    prefetched.local.source.PrefetchPlayers({ Wearing(CUSTOM_ITEM), Wearing(CUSTOM_ITEM + 1) });
    CHECK(prefetched.WaitComposed(2));
    CHECK(prefetched.Read(Wearing(CUSTOM_ITEM)) == drawn.Read(Wearing(CUSTOM_ITEM)));
    CHECK(prefetched.Read(Wearing(CUSTOM_ITEM + 1)) == drawn.Read(Wearing(CUSTOM_ITEM + 1)));
    CHECK(prefetched.composed == 2);
}

// Reading right away races the worker for the same skin: whoever comes second waits, and nothing composes twice.
TEST(PlayerDrawnWhileItIsPrefetchedIsComposedOnce) {
    SkinSource skins("player-skin-race");
    skins.local.source.PrefetchPlayers({ Wearing(CUSTOM_ITEM), Wearing(CUSTOM_ITEM + 1) });
    CHECK(!skins.Read(Wearing(CUSTOM_ITEM)).empty());
    CHECK(skins.WaitComposed(2));
    skins.Read(Wearing(CUSTOM_ITEM));
    CHECK(skins.composed == 2);
}

static std::vector<uint8_t> ReadBody(SkinSource& skins) {
    std::vector<uint8_t> bytes;
    std::string error;
    CHECK(skins.local.source.Read(Retail::NpcBodyModelName(BODY_MODEL).c_str(), bytes, error));
    return bytes;
}

// Whether the next read of the body is served from memory: with its converted entry gone, any other converts it again,
// which writes the entry back.
static bool NextBodyIsHeld(SkinSource& skins) {
    std::filesystem::path entry = Retail::ConvertedNpcBodyPath(skins.local.config, BODY_MODEL);
    CHECK(std::filesystem::remove(entry));
    CHECK(!ReadBody(skins).empty());
    return !std::filesystem::exists(entry);
}

TEST(PrefetchedPlayersBodyIsHeldForItsFirstRead) {
    SkinSource drawn("player-body-drawn");
    SkinSource prefetched("player-body-prefetched");
    prefetched.local.source.PrefetchPlayers({ Wearing(CUSTOM_ITEM) });
    CHECK(prefetched.WaitComposed(1));   // The body comes before the skin.
    CHECK(ReadBody(prefetched) == ReadBody(drawn));
    CHECK(!NextBodyIsHeld(prefetched));
}

TEST(ABodyIsServedFromMemoryUntilThePlayerListEnds) {
    SkinSource held("player-body-held");
    held.local.source.PrefetchPlayers({ Wearing(CUSTOM_ITEM) });
    CHECK(held.WaitComposed(1));
    CHECK(NextBodyIsHeld(held));

    SkinSource ended("player-body-ended");
    ended.local.source.PrefetchPlayers({ Wearing(CUSTOM_ITEM) });
    CHECK(ended.WaitComposed(1));
    ended.local.source.PrefetchPlayers({});
    CHECK(!NextBodyIsHeld(ended));
}

TEST(TheNextPlayerListHoldsItsBodiesAgain) {
    SkinSource skins("player-body-again");
    skins.local.source.PrefetchPlayers({ Wearing(CUSTOM_ITEM) });
    CHECK(skins.WaitComposed(1));
    ReadBody(skins);
    skins.local.source.PrefetchPlayers({});
    skins.local.source.PrefetchPlayers({ Wearing(CUSTOM_ITEM + 1) });
    CHECK(skins.WaitComposed(2));
    CHECK(NextBodyIsHeld(skins));
}

// Waits for the worker by the body it holds last, then says whether the next read finds it held.
static bool WaitHeld(SkinSource& skins) {
    std::filesystem::path entry = Retail::ConvertedNpcBodyPath(skins.local.config, BODY_MODEL);
    for (int tries = 0; tries < 500 && !std::filesystem::exists(entry); tries++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    return NextBodyIsHeld(skins);
}

TEST(PrefetchedBodiesAreHeldWithoutASkin) {
    SkinSource skins("player-bodies-only");
    skins.local.source.PrefetchPlayerBodies({ Wearing(CUSTOM_ITEM) });
    CHECK(WaitHeld(skins));
    CHECK(skins.composed == 0);
}

TEST(PrefetchedBodiesAreHeldAgainAfterTheirRead) {
    SkinSource skins("player-bodies-again");
    skins.local.source.PrefetchPlayerBodies({ Wearing(CUSTOM_ITEM) });
    CHECK(WaitHeld(skins));
    ReadBody(skins);   // Writes the entry back.
    skins.local.source.PrefetchPlayerBodies({ Wearing(CUSTOM_ITEM) });
    CHECK(WaitHeld(skins));
}

TEST(ABodyTheNextListDoesNotNameIsDropped) {
    SkinSource skins("player-bodies-dropped");
    skins.local.source.PrefetchPlayerBodies({ Wearing(CUSTOM_ITEM) });
    CHECK(WaitHeld(skins));
    ReadBody(skins);
    skins.local.source.PrefetchPlayerBodies({ Wearing(CUSTOM_ITEM) });
    Retail::PlayerAppearance other;
    other.race = 200;   // No such race: the list names no body.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    skins.local.source.PrefetchPlayerBodies({ other });
    CHECK(!WaitHeld(skins));
}

TEST(TheEndOfThePlayerListDropsItsSkins) {
    SkinSource skins("player-skins-dropped");
    skins.local.source.PrefetchPlayers({ Wearing(CUSTOM_ITEM) });
    CHECK(skins.WaitComposed(1));
    skins.local.source.PrefetchPlayers({});
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(!skins.Read(Wearing(CUSTOM_ITEM)).empty() && skins.composed == 2);
}
