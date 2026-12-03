#include <algorithm>
#include "Engine/Source/Retail/ItemTables.h"
#include "Engine/Source/Retail/RetailNpcDisplay.h"
#include "Engine/Source/Retail/RetailPlayerLook.h"
#include "Tools/Tests/Check.h"
#include "Tools/Tests/Db2Fixtures.h"

using Retail::ChosenMaterial;
using Retail::CustomizationIndex;
using Retail::PlayerAppearance;
using Retail::LookOptions;
using Retail::RetailPlayerOptions;
using Retail::RetailPlayerRequirements;

// A player's look on a retail body. Human male's options in the pinned build's order (Face, Skin Color, Hair
// Style), cut down to a few choices each: skin colours show the base skin (target 1) and the underwear (13), faces
// depend on the skin colour (their elements name it as the related choice), hair styles show a geoset. Every choice
// names a ChrCustomizationReq: EVERYONE offers it at creation to every class, DEATH_KNIGHT to death knights only,
// TRANSMOG never at creation.

constexpr uint32_t FACE = 10;
constexpr uint32_t SKIN = 9;
constexpr uint32_t HAIR = 11;
constexpr uint32_t EVERYONE = 141;
constexpr uint32_t DEATH_KNIGHT = 53;
constexpr uint32_t TRANSMOG = 10;
constexpr uint32_t WARRIOR = 1;
constexpr uint32_t DEATH_KNIGHT_CLASS = 6;
static const LookOptions HUMAN_MALE_LOOK = { SKIN, FACE, HAIR, 0, 0 };

// ChrCustomizationOption: Name, ID (inline), SecondaryID, Flags, ChrModelID, OrderIndex, and seven more.
static FixtureTable OptionTable(const std::vector<std::array<uint32_t, 3>>& options) {   // id, ChrModel, order.
    std::vector<Db2Row> rows;
    for (const auto& o : options) {
        std::vector<uint32_t> values(13, 0);
        values[1] = o[0];
        values[4] = o[1];
        values[5] = o[2];
        rows.push_back({ o[0], values });
    }
    return PlainTable(Retail::CHR_CUSTOMIZATION_OPTION_LAYOUT, std::vector<uint32_t>(13, 1), rows);
}

struct Tables {
    FixtureTable choices, elements, geosets, materials, textureFiles;
};

static Tables HumanMaleTables() {
    Tables t;
    std::vector<Db2Row> rows;
    // ChrCustomizationChoice: option in column 2, requirement in 3, order index in 5. Skin 4 is a death knight's, 5 a
    // transmog's.
    const std::vector<std::array<uint32_t, 4>> choices = { { 1, SKIN, 0, EVERYONE }, { 2, SKIN, 1, EVERYONE }, { 3, SKIN, 2, EVERYONE },
        { 4, SKIN, 3, DEATH_KNIGHT }, { 5, SKIN, 4, TRANSMOG }, { 100, FACE, 0, EVERYONE }, { 101, FACE, 1, EVERYONE }, { 200, HAIR, 0, EVERYONE },
        { 201, HAIR, 1, EVERYONE } };
    for (const auto& c : choices) {
        std::vector<uint32_t> values(11, 0);
        values[2] = c[1];
        values[3] = c[3];
        values[5] = c[2];
        rows.push_back({ c[0], values });
    }
    t.choices = PlainTable(Retail::CHR_CUSTOMIZATION_CHOICE_LAYOUT, std::vector<uint32_t>(11, 1), rows);

    // ChrCustomizationElement: choice, related choice, geoset, column 3, material.
    rows.clear();
    const std::vector<std::array<uint32_t, 5>> elements = { { 1, 1, 0, 0, 5001 }, { 2, 2, 0, 0, 5002 }, { 3, 2, 0, 0, 5012 }, { 4, 3, 0, 0, 5003 },
        { 5, 100, 1, 0, 6001 }, { 6, 100, 2, 0, 6002 }, { 7, 101, 2, 0, 6102 }, { 8, 200, 0, 7000, 0 }, { 9, 201, 0, 7001, 0 } };
    for (const auto& e : elements) {
        std::vector<uint32_t> values(13, 0);
        values[0] = e[1];
        values[1] = e[2];
        values[2] = e[3];
        values[4] = e[4];
        rows.push_back({ e[0], values });
    }
    t.elements = PlainTable(Retail::CHR_CUSTOMIZATION_ELEMENT_LAYOUT, std::vector<uint32_t>(13, 1), rows);

    t.geosets = PlainTable(Retail::CHR_CUSTOMIZATION_GEOSET_LAYOUT, { 1, 1, 1 }, { { 7000, { 0, 5, 0 } }, { 7001, { 0, 6, 0 } } });

    // ChrCustomizationMaterial: target, material resource; TextureFileData: file, usage, resource.
    const std::vector<std::array<uint32_t, 3>> materials = { { 5001, 1, 81 }, { 5002, 1, 82 }, { 5012, 13, 92 }, { 5003, 1, 83 },
        { 6001, 4, 61 }, { 6002, 4, 62 }, { 6102, 4, 72 } };
    rows.clear();
    std::vector<Db2Row> files;
    std::vector<uint32_t> relations;
    for (const auto& m : materials) {
        rows.push_back({ m[0], { m[1], m[2] } });
        files.push_back({ 900000 + m[2], { 900000 + m[2], 0, m[2] } });
        relations.push_back(m[2]);
    }
    t.materials = PlainTable(Retail::CHR_CUSTOMIZATION_MATERIAL_LAYOUT, { 1, 1 }, rows);
    t.textureFiles = PlainTable(Retail::TEXTURE_FILE_DATA_LAYOUT, { 1, 1, 1 }, files, relations);
    return t;
}

// ChrCustomizationReq: source, ReqType (1 creation, 2 barber shop, 4 transmog), ClassMask, and seven more.
static RetailPlayerRequirements Requirements() {
    const std::vector<std::array<uint32_t, 3>> reqs = { { EVERYONE, 3, 0xFFFFFFFF }, { DEATH_KNIGHT, 3, 1 << (DEATH_KNIGHT_CLASS - 1) }, { TRANSMOG, 4, 0 } };
    std::vector<Db2Row> rows;
    for (const auto& r : reqs) {
        std::vector<uint32_t> values(10, 0);
        values[1] = r[1];
        values[2] = r[2];
        rows.push_back({ r[0], values });
    }
    FixtureTable table = PlainTable(Retail::CHR_CUSTOMIZATION_REQ_LAYOUT, { 1, 1, 1, 1, 1, 1, 1, 1, 2 }, rows);
    RetailPlayerRequirements requirements;
    std::string error;
    requirements.Load(table, error);
    return requirements;
}

static CustomizationIndex Index(const Tables& t) {
    CustomizationIndex index;
    index.Build({ t.choices, t.elements, t.geosets, t.materials, t.textureFiles });
    return index;
}

static bool HasMaterial(const Retail::NpcLook& look, uint32_t target, uint32_t file) {
    return std::find(look.materials.begin(), look.materials.end(), ChosenMaterial { target, file }) != look.materials.end();
}

TEST(PlayerOptionsListEachChrModelsOptionsByOrder) {
    FixtureTable table = OptionTable({ { SKIN, 1, 1 }, { HAIR, 1, 2 }, { FACE, 1, 0 }, { 14, 2, 0 } });
    RetailPlayerOptions options;
    std::string error;

    CHECK(options.Load(table, error));
    CHECK(options.Options(1) == std::vector<uint32_t>({ FACE, SKIN, HAIR }));
    CHECK(options.Options(2) == std::vector<uint32_t>({ 14 }));
    CHECK(options.Options(3).empty());
}

TEST(PlayerOptionsRefuseAnUnknownLayout) {
    FixtureTable table = PlainTable(0x12345678, std::vector<uint32_t>(13, 1), { { 9, std::vector<uint32_t>(13, 0) } });
    RetailPlayerOptions options;
    std::string error;

    CHECK(!options.Load(table, error));
    CHECK(!error.empty());
}

static std::set<uint32_t> Choices(const PlayerAppearance& appearance, const std::vector<uint32_t>& options = { FACE, SKIN, HAIR }) {
    CustomizationIndex index = Index(HumanMaleTables());
    return Retail::PlayerChoices(index, Requirements(), HUMAN_MALE_LOOK, options, appearance);
}

TEST(PlayerChoicesTakeEachLookValueFromItsOption) {
    CHECK(Choices({ 1, 0, WARRIOR, 1, 1, 1, 0, 0 }) == std::set<uint32_t>({ 2, 101, 201 }));
    CHECK(Choices({ 1, 0, WARRIOR, 2, 0, 0, 0, 0 }) == std::set<uint32_t>({ 3, 100, 200 }));
}

TEST(PlayerChoicesSkipChoicesOfAnotherClass) {
    CHECK(Choices({ 1, 0, DEATH_KNIGHT_CLASS, 3, 0, 0, 0, 0 }) == std::set<uint32_t>({ 4, 100, 200 }));
    CHECK(Choices({ 1, 0, WARRIOR, 3, 0, 0, 0, 0 }) == std::set<uint32_t>({ 3, 100, 200 }));
}

TEST(PlayerChoicesClampAValuePastTheAllowedChoices) {
    CHECK(Choices({ 1, 0, WARRIOR, 9, 7, 0, 0, 0 }) == std::set<uint32_t>({ 3, 101, 200 }));
}

// Skin 5 is a transmog's, which no class may pick; skin 4 is a death knight's, without a material of its own.
TEST(PlayerTextureFilesAreWhatAnyClassMayShow) {
    CustomizationIndex index = Index(HumanMaleTables());
    std::vector<uint32_t> all = { 900061, 900062, 900072, 900081, 900082, 900083, 900092 };

    CHECK(Retail::PlayerTextureFiles(index, Requirements(), HUMAN_MALE_LOOK, { FACE, SKIN, HAIR }) == all);
    CHECK(Retail::PlayerTextureFiles(index, Requirements(), HUMAN_MALE_LOOK, {}).empty());
}

TEST(PlayerTextureFilesOfAnOptionOutsideTheLookAreItsFirstChoices) {
    CustomizationIndex index = Index(HumanMaleTables());
    LookOptions skinOnly = { SKIN, 0, 0, 0, 0 };
    std::vector<uint32_t> files = Retail::PlayerTextureFiles(index, Requirements(), skinOnly, { FACE, SKIN, HAIR });

    CHECK(std::find(files.begin(), files.end(), 900061) != files.end());
    CHECK(std::find(files.begin(), files.end(), 900072) == files.end());
}

TEST(OptionsOutsideTheLookTakeTheirFirstAllowedChoice) {
    CustomizationIndex index = Index(HumanMaleTables());
    LookOptions skinOnly = { SKIN, 0, 0, 0, 0 };

    CHECK(Retail::PlayerChoices(index, Requirements(), skinOnly, { FACE, SKIN, HAIR }, { 1, 0, WARRIOR, 1, 1, 1, 0, 0 })
        == std::set<uint32_t>({ 2, 100, 200 }));
}

TEST(RequirementsAllowAChoiceByTypeAndClass) {
    RetailPlayerRequirements requirements = Requirements();

    CHECK(requirements.Allows(EVERYONE, WARRIOR) && requirements.Allows(EVERYONE, DEATH_KNIGHT_CLASS));
    CHECK(requirements.Allows(DEATH_KNIGHT, DEATH_KNIGHT_CLASS) && !requirements.Allows(DEATH_KNIGHT, WARRIOR));
    CHECK(!requirements.Allows(TRANSMOG, WARRIOR));
    CHECK(requirements.Allows(0, WARRIOR) && !requirements.Allows(999, WARRIOR));
}

TEST(RequirementsRefuseAnUnknownLayout) {
    FixtureTable table = PlainTable(0x12345678, { 1, 1, 1, 1, 1, 1, 1, 1, 2 }, { { 1, std::vector<uint32_t>(10, 0) } });
    RetailPlayerRequirements requirements;
    std::string error;

    CHECK(!requirements.Load(table, error) && !error.empty());
}

TEST(HumanMaleNamesAnOptionForEveryLookValue) {
    LookOptions options;

    CHECK(Retail::LookOptionsOf(1, options) && options == LookOptions({ 9, 10, 11, 12, 13 }));
    CHECK(!Retail::LookOptionsOf(999, options));
}

TEST(EveryClassicBodyNamesAnOptionForEveryLookValue) {
    for (uint32_t race : { 1, 2, 3, 4, 5, 6, 7, 8, 10, 11 }) {
        for (uint32_t sex : { 0, 1 }) {
            LookOptions options;
            uint32_t chrModel = Retail::ClassicChrModel(race, sex);
            CHECK(chrModel && Retail::LookOptionsOf(chrModel, options));
            CHECK(std::all_of(options.begin(), options.end(), [](uint32_t option) { return option != 0; }));
        }
    }
    CHECK(Retail::ClassicChrModel(10, 1) == 20 && Retail::ClassicChrModel(11, 0) == 21 && Retail::ClassicChrModel(9, 0) == 0);
}

TEST(ClassicBodiesPickTheOptionTheir335LabelNames) {
    LookOptions options;

    // Human female piercings, tauren horns and facial hair, draenei female horns.
    CHECK(Retail::LookOptionsOf(2, options) && options == LookOptions({ 14, 15, 16, 17, 501 }));
    CHECK(Retail::LookOptionsOf(11, options) && options == LookOptions({ 68, 378, 71, 72, 73 }));
    CHECK(Retail::LookOptionsOf(22, options) && options == LookOptions({ 133, 134, 135, 136, 137 }));
}

TEST(PlayerLookShowsTheSkinItsFaceAndTheChosenHair) {
    CustomizationIndex index = Index(HumanMaleTables());

    Retail::NpcLook look = index.LookOf(Choices({ 1, 0, WARRIOR, 1, 0, 1, 0, 0 }));

    CHECK(HasMaterial(look, 1, 900082) && HasMaterial(look, 13, 900092));
    CHECK(HasMaterial(look, 4, 900062) && !HasMaterial(look, 4, 900061));
    CHECK(look.geosets.size() == 1 && look.geosets[0] == Retail::CustomizationGeoset({ 0, 6 }));
}
