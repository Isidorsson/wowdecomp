#include "Engine/Source/Retail/RetailPath.h"
#include "Engine/Source/Retail/RetailPlayerBody.h"
#include "Tools/Tests/Check.h"

using Retail::DisplayRow;
using Retail::PlayerAppearance;
using Retail::PlayerBodies;
using Retail::PlayerBodyDisplay;
using Retail::PlayerBodyIsRetail;

// P1: players on retail bodies. Human male only for now; everything else keeps the installed body.

TEST(PlayerBodiesStockKeepsEveryInstalledBody) {
    CHECK(!PlayerBodyIsRetail(PlayerBodies::Stock, 1, 0));
    CHECK(!PlayerBodyIsRetail(PlayerBodies::Stock, 2, 1));
}

TEST(PlayerBodiesRetailDrawEveryClassicRaceAndSex) {
    for (uint32_t race : { 1, 2, 3, 4, 5, 6, 7, 8, 10, 11 }) {
        CHECK(PlayerBodyIsRetail(PlayerBodies::Retail, race, 0) && PlayerBodyIsRetail(PlayerBodies::Retail, race, 1));
    }
    CHECK(!PlayerBodyIsRetail(PlayerBodies::Retail, 9, 0));
    CHECK(!PlayerBodyIsRetail(PlayerBodies::Retail, 12, 0));
    CHECK(!PlayerBodyIsRetail(PlayerBodies::Retail, 0, 0));
    CHECK(!PlayerBodyIsRetail(PlayerBodies::Retail, 1, 2));
}

static DisplayRow HumanMaleDisplay() {
    DisplayRow row;
    row.id = 49;
    row.modelId = 49;
    row.soundId = 1;
    row.scale = 1.0f;
    row.alpha = 255;
    row.portrait = "";
    row.sizeClass = 1;
    row.bloodId = 1;
    row.npcSoundId = 3;
    return row;
}

TEST(PlayerBodyDisplayChangesOnlyTheModel) {
    DisplayRow stock = HumanMaleDisplay();
    DisplayRow served = PlayerBodyDisplay(stock, 0x02000000 + 113245);

    CHECK(served.modelId == 0x02000000 + 113245);
    CHECK(served.id == 49 && served.soundId == 1 && served.scale == 1.0f && served.alpha == 255);
    CHECK(served.sizeClass == 1 && served.bloodId == 1 && served.npcSoundId == 3 && served.extendedDisplayId == 0);
    CHECK(served.variations[0].empty() && served.geosetData == 0);
}

TEST(PlayerSkinNameCarriesTheWholeAppearance) {
    PlayerAppearance appearance { 1, 0, 6, 3, 1, 2, 4, 5, { 9891, 0, 0, 9892, 9893, 0, 0, 0 }, { 1, 5, 2, 7, 40, 9 } };
    std::string name = Retail::PlayerSkinName(appearance);
    PlayerAppearance parsed;

    CHECK(name == "retail-player-1-0-6-3-1-2-4-5-9891-0-0-9892-9893-0-0-0-1-5-2-7-40-9.blp");
    CHECK(Retail::ParsePlayerSkinName(Retail::NormalizePath(("Textures\\BakedNpcTextures\\" + name).c_str()), parsed));
    CHECK(parsed == appearance);
    CHECK(Retail::ParsePlayerSkinName(Retail::NormalizePath(name.c_str()), parsed) && parsed == appearance);
}

TEST(PlayerSkinNameRefusesOtherNames) {
    PlayerAppearance parsed;
    CHECK(!Retail::ParsePlayerSkinName("textures/bakednpctextures/retail-player-1-0-3.blp", parsed));
    CHECK(!Retail::ParsePlayerSkinName("textures/bakednpctextures/retail-player-1-0-1-3-1-2-4.blp", parsed));
    CHECK(!Retail::ParsePlayerSkinName("textures/bakednpctextures/retail-player-1-0-1-3-1-2-4-5.blp", parsed));
    CHECK(!Retail::ParsePlayerSkinName("textures/bakednpctextures/retail-player-1-0-1-3-1-2-4-5-0-0-0-0-0-0-0-0.blp", parsed));
    CHECK(!Retail::ParsePlayerSkinName("textures/bakednpctextures/retail-player-1-0-1-3-1-2-4-5-0-0-0-0-0-0-0-0-0-0-0-0-0-0-0.blp", parsed));
    CHECK(!Retail::ParsePlayerSkinName("textures/bakednpctextures/retail-player-1-0-1-3-1-2-4-x.blp", parsed));
    CHECK(!Retail::ParsePlayerSkinName("character/retail-player-1-0-1-3-1-2-4-5.m2", parsed));
    CHECK(!Retail::ParsePlayerSkinName("textures/bakednpctextures/retail-1121068_npc165251.blp", parsed));
}

TEST(PlayerSkinNamesAreClaimedAndNoFileDataId) {
    Retail::AliasTable aliases;
    uint32_t id = 0;
    std::string normalized = "textures/bakednpctextures/retail-player-1-0-1-3-1-2-4-5-0-0-0-0-0-0-0-0-0-0-0-0-0-0.blp";

    CHECK(Retail::ClaimsPath(normalized, aliases));
    CHECK(!Retail::ParseRetailPath(normalized, id));
}
