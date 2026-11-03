#include "Engine/Source/Retail/RetailPlayerSkin.h"
#include "Tools/Tests/Check.h"
#include "Tools/Tests/Db2Fixtures.h"

using Retail::ChosenMaterial;
using Retail::CompositeRect;
using Retail::PlannedLayer;
using Retail::SkinLayout;
using Retail::TextureLayer;

// P1: a retail body's skin texture. Layout 103 (Human male) as the pinned build has it: 2048x1024, the classic
// sections doubled in the left half, the face (9, 10) the whole right half.

static const std::vector<std::array<uint32_t, 5>> HUMAN_MALE_SECTIONS = { { 0, 0, 0, 512, 256 }, { 1, 0, 256, 512, 256 }, { 2, 0, 512, 512, 128 },
    { 3, 512, 0, 512, 256 }, { 4, 512, 256, 512, 128 }, { 5, 512, 384, 512, 256 }, { 6, 512, 640, 512, 256 }, { 7, 512, 896, 512, 128 },
    { 9, 1024, 0, 1024, 1024 }, { 10, 1024, 0, 1024, 1024 } };

// CharComponentTextureSections: layout (inline relation), type, x, y, width, height, overlap mask.
static FixtureTable SectionTable(uint32_t layout) {
    std::vector<Db2Row> rows;
    uint32_t id = 1000;
    for (const auto& s : HUMAN_MALE_SECTIONS) {
        rows.push_back({ id++, { layout, s[0], s[1], s[2], s[3], s[4], 0 } });
    }
    return PlainTable(Retail::CHAR_COMPONENT_TEXTURE_SECTIONS_LAYOUT, { 1, 1, 1, 1, 1, 1, 1 }, rows);
}

// ChrModelMaterial: id (inline), layout, texture type, width, height, flags, one more.
static FixtureTable MaterialTable(uint32_t layout) {
    return PlainTable(Retail::CHR_MODEL_MATERIAL_LAYOUT, { 1, 1, 1, 1, 1, 1, 1 },
        { { 4, { 4, layout, 1, 2048, 1024, 0, 0 } }, { 6, { 6, layout, 6, 512, 256, 0, 0 } }, { 8, { 8, layout, 19, 256, 128, 0, 0 } } });
}

static SkinLayout HumanMaleLayout() {
    FixtureTable sections = SectionTable(103);
    FixtureTable materials = MaterialTable(103);
    Retail::RetailSkinLayouts layouts;
    std::string error;
    CHECK(layouts.Load(sections, materials, error));
    const SkinLayout* layout = layouts.Layout(103);
    return layout ? *layout : SkinLayout();
}

TEST(SkinLayoutsReadTheSkinSizeAndSections) {
    SkinLayout layout = HumanMaleLayout();

    CHECK(layout.width == 2048 && layout.height == 1024);
    CHECK(layout.sections.size() == HUMAN_MALE_SECTIONS.size());
    bool face = false;
    for (const Retail::SkinSection& section : layout.sections) {
        face = face || (section.type == 10 && section.rect == CompositeRect { 1024, 0, 1024, 1024 });
    }
    CHECK(face);
}

TEST(SkinLayoutsKnowNoLayoutWithoutASkinSize) {
    FixtureTable sections = SectionTable(103);
    FixtureTable materials = PlainTable(Retail::CHR_MODEL_MATERIAL_LAYOUT, { 1, 1, 1, 1, 1, 1, 1 }, { { 6, { 6, 103, 6, 512, 256, 0, 0 } } });
    Retail::RetailSkinLayouts layouts;
    std::string error;

    CHECK(layouts.Load(sections, materials, error));
    CHECK(layouts.Layout(103) == nullptr && layouts.Layout(999) == nullptr);
}

TEST(SkinLayoutsRefuseAnUnknownLayout) {
    FixtureTable sections = PlainTable(0x12345678, { 1, 1, 1, 1, 1, 1, 1 }, { { 1, { 103, 0, 0, 0, 1, 1, 0 } } });
    FixtureTable materials = MaterialTable(103);
    Retail::RetailSkinLayouts layouts;
    std::string error;

    CHECK(!layouts.Load(sections, materials, error));
    CHECK(!error.empty());
}

// Human male's skin layers that phase 1 draws, out of order, and the hair layer (type 6), which is not the skin's.
static const std::vector<TextureLayer> LAYERS = { { 1, 9, 13, 15, 32 }, { 6, 1, 10, 1, 0xFFFFFFFF }, { 1, 0, 1, 1, 0xFFFFFFFF },
    { 1, 3, 5, 15, 1024 }, { 1, 2, 4, 15, 512 } };

TEST(PlanSkinLayersPlacesEachChosenMaterialByItsLayer) {
    std::vector<ChosenMaterial> materials = { { 13, 513 }, { 1, 501 }, { 5, 505 }, { 10, 510 } };

    std::vector<PlannedLayer> planned = Retail::PlanSkinLayers(LAYERS, HumanMaleLayout(), materials, 1024, 512);

    // Base skin on the whole texture, then the face (section 10) and the underwear (section 5), halved. Target 4
    // has no material, and the hair is not a skin layer.
    std::vector<PlannedLayer> expected = { { 501, { 0, 0, 1024, 512 }, 1 }, { 505, { 512, 0, 512, 512 }, 15 }, { 513, { 256, 192, 256, 128 }, 15 } };
    CHECK(planned == expected);
}

TEST(PlanSkinLayersDrawsAMaskOfTwoSectionsTwice) {
    std::vector<TextureLayer> layers = { { 1, 4, 30, 6, (1u << 3) | (1u << 5) } };

    std::vector<PlannedLayer> planned = Retail::PlanSkinLayers(layers, HumanMaleLayout(), { { 30, 530 } }, 2048, 1024);

    std::vector<PlannedLayer> expected = { { 530, { 512, 0, 512, 256 }, 6 }, { 530, { 512, 384, 512, 256 }, 6 } };
    CHECK(planned == expected);
}

TEST(PlanSkinLayersIsEmptyWithoutASkinSize) {
    CHECK(Retail::PlanSkinLayers(LAYERS, SkinLayout(), { { 1, 501 } }, 1024, 512).empty());
}

// P3: worn items paint the skin, in the classic layer order (CharacterComponent.cpp s_itemPriority and UpdateItem).

using Retail::BodyTexture;
using Retail::RetailItemDisplay;
using Retail::WornDisplays;

static RetailItemDisplay Worn(std::initializer_list<std::pair<size_t, BodyTexture>> body, std::array<uint32_t, 3> geosetGroups = {}) {
    RetailItemDisplay display;
    for (const auto& [section, texture] : body) {
        display.body[section] = texture;
    }
    display.geosetGroups = geosetGroups;
    return display;
}

static BodyTexture Both(uint32_t file) {
    return { file, file };
}

// The halved Human male rects of the sections the tests dress.
static const CompositeRect ARM_LOWER = { 0, 128, 256, 128 };
static const CompositeRect TORSO_UPPER = { 256, 0, 256, 128 };
static const CompositeRect TORSO_LOWER = { 256, 128, 256, 64 };
static const CompositeRect LEG_LOWER = { 256, 320, 256, 128 };

TEST(WornLayersPlaceEachTextureInItsSection) {
    RetailItemDisplay shirt = Worn({ { 3, Both(701) } });
    WornDisplays worn = {};
    worn[Retail::WORN_SHIRT] = &shirt;

    std::vector<PlannedLayer> expected = { { 701, TORSO_UPPER, Retail::BLEND_ALPHA } };
    CHECK(Retail::PlanWornLayers(worn, 0, HumanMaleLayout(), 1024, 512) == expected);
}

TEST(WornLayersPutTheShirtUnderTheChestAndTheBeltOverTheTabard) {
    RetailItemDisplay shirt = Worn({ { 3, Both(701) }, { 4, Both(702) } });
    RetailItemDisplay chest = Worn({ { 3, Both(711) }, { 4, Both(712) } });
    RetailItemDisplay belt = Worn({ { 4, Both(722) } });
    RetailItemDisplay tabard = Worn({ { 4, Both(732) } });
    WornDisplays worn = {};
    worn[Retail::WORN_TABARD] = &tabard;
    worn[Retail::WORN_BELT] = &belt;
    worn[Retail::WORN_CHEST] = &chest;
    worn[Retail::WORN_SHIRT] = &shirt;

    std::vector<PlannedLayer> expected = { { 701, TORSO_UPPER, 15 }, { 711, TORSO_UPPER, 15 }, { 702, TORSO_LOWER, 15 }, { 712, TORSO_LOWER, 15 },
        { 732, TORSO_LOWER, 15 }, { 722, TORSO_LOWER, 15 } };
    CHECK(Retail::PlanWornLayers(worn, 0, HumanMaleLayout(), 1024, 512) == expected);
}

TEST(WornLayersPutGlovesOverBracersAndSleevesOverBoth) {
    RetailItemDisplay sleeves = Worn({ { 1, Both(711) } }, { 1, 0, 0 });
    RetailItemDisplay bracers = Worn({ { 1, Both(741) } });
    RetailItemDisplay gloves = Worn({ { 1, Both(751) } });
    WornDisplays worn = {};
    worn[Retail::WORN_CHEST] = &sleeves;
    worn[Retail::WORN_BRACERS] = &bracers;
    worn[Retail::WORN_GLOVES] = &gloves;

    std::vector<PlannedLayer> sleevesOver = { { 741, ARM_LOWER, 15 }, { 751, ARM_LOWER, 15 }, { 711, ARM_LOWER, 15 } };
    CHECK(Retail::PlanWornLayers(worn, 0, HumanMaleLayout(), 1024, 512) == sleevesOver);

    RetailItemDisplay cuffs = Worn({ { 1, Both(752) } }, { 1, 0, 0 });
    worn[Retail::WORN_GLOVES] = &cuffs;
    std::vector<PlannedLayer> cuffsOver = { { 741, ARM_LOWER, 15 }, { 711, ARM_LOWER, 15 }, { 752, ARM_LOWER, 15 } };
    CHECK(Retail::PlanWornLayers(worn, 0, HumanMaleLayout(), 1024, 512) == cuffsOver);
}

TEST(WornLayersPutARobeOverTrousersAndHighBootsOverPlainOnes) {
    RetailItemDisplay robe = Worn({ { 6, Both(716) } }, { 0, 0, 1 });
    RetailItemDisplay flared = Worn({ { 6, Both(756) } }, { 0, 0, 1 });
    WornDisplays worn = {};
    worn[Retail::WORN_PANTS] = &flared;
    worn[Retail::WORN_CHEST] = &robe;

    std::vector<PlannedLayer> robeOver = { { 756, LEG_LOWER, 15 }, { 716, LEG_LOWER, 15 } };
    CHECK(Retail::PlanWornLayers(worn, 0, HumanMaleLayout(), 1024, 512) == robeOver);

    RetailItemDisplay pants = Worn({ { 6, Both(757) } });
    RetailItemDisplay boots = Worn({ { 6, Both(766) } }, { 1, 0, 0 });
    worn = {};
    worn[Retail::WORN_BOOTS] = &boots;
    worn[Retail::WORN_PANTS] = &pants;
    std::vector<PlannedLayer> bootsOver = { { 757, LEG_LOWER, 15 }, { 766, LEG_LOWER, 15 } };
    CHECK(Retail::PlanWornLayers(worn, 0, HumanMaleLayout(), 1024, 512) == bootsOver);
}

TEST(WornLayersTakeTheTextureOfTheSexAndLeaveOutAMissingOne) {
    RetailItemDisplay shirt = Worn({ { 3, { 701, 801 } }, { 4, { 702, 0 } } });
    WornDisplays worn = {};
    worn[Retail::WORN_SHIRT] = &shirt;

    std::vector<PlannedLayer> female = { { 801, TORSO_UPPER, 15 } };
    CHECK(Retail::PlanWornLayers(worn, 1, HumanMaleLayout(), 1024, 512) == female);
    std::vector<PlannedLayer> male = { { 701, TORSO_UPPER, 15 }, { 702, TORSO_LOWER, 15 } };
    CHECK(Retail::PlanWornLayers(worn, 0, HumanMaleLayout(), 1024, 512) == male);
}

TEST(WornLayersPutAGuildDesignInPlaceOfTheTabardAndUnderTheBelt) {
    RetailItemDisplay chest = Worn({ { 3, Both(711) } });
    RetailItemDisplay belt = Worn({ { 4, Both(722) } });
    RetailItemDisplay tabard = Worn({ { 3, Both(732) }, { 4, Both(733) } });
    Retail::GuildFiles guild = {};
    guild[3] = { 801, 802, 803 };
    guild[4] = { 804, 0, 806 };
    Retail::WornOutfit outfit;
    outfit.items[Retail::WORN_CHEST] = &chest;
    outfit.items[Retail::WORN_BELT] = &belt;
    outfit.items[Retail::WORN_TABARD] = &tabard;
    outfit.guild = &guild;

    std::vector<PlannedLayer> expected = { { 711, TORSO_UPPER, 15 }, { 801, TORSO_UPPER, 15 }, { 802, TORSO_UPPER, 15 }, { 803, TORSO_UPPER, 15 },
        { 804, TORSO_LOWER, 15 }, { 806, TORSO_LOWER, 15 }, { 722, TORSO_LOWER, 15 } };
    CHECK(Retail::PlanWornLayers(outfit, 0, HumanMaleLayout(), 1024, 512) == expected);
}

// Garments leave the skin under items, as the classic CreateRequestTU and CreateRequestLU leave the underwear out.

static const std::vector<ChosenMaterial> SKIN_AND_GARMENTS = { { 1, 501 }, { Retail::BOTTOM_GARMENT_TARGET, 513 }, { Retail::TOP_GARMENT_TARGET, 514 } };

static std::vector<uint32_t> UncoveredFiles(const Retail::WornOutfit& outfit, uint32_t sex = 1) {
    std::vector<uint32_t> files;
    for (const ChosenMaterial& material : Retail::UncoveredMaterials(SKIN_AND_GARMENTS, outfit, sex)) {
        files.push_back(material.file);
    }
    return files;
}

static const std::vector<uint32_t> ALL_GARMENTS = { 501, 513, 514 };
static const std::vector<uint32_t> ONLY_BOTTOM = { 501, 513 };
static const std::vector<uint32_t> ONLY_TOP = { 501, 514 };

TEST(GarmentsStayWithNothingWorn) {
    CHECK(UncoveredFiles(Retail::WornOutfit()) == ALL_GARMENTS);
}

TEST(GarmentsTopGoesUnderAChestOrShirtOnTheUpperTorso) {
    RetailItemDisplay upperTorso = Worn({ { 3, Both(711) } });
    for (Retail::WornSlot slot : { Retail::WORN_CHEST, Retail::WORN_SHIRT }) {
        Retail::WornOutfit outfit;
        outfit.items[slot] = &upperTorso;
        CHECK(UncoveredFiles(outfit) == ONLY_BOTTOM);
    }
}

TEST(GarmentsBottomGoesUnderPantsOrARobeOnTheUpperLeg) {
    RetailItemDisplay upperLeg = Worn({ { 5, Both(721) } });
    for (Retail::WornSlot slot : { Retail::WORN_PANTS, Retail::WORN_CHEST }) {
        Retail::WornOutfit outfit;
        outfit.items[slot] = &upperLeg;
        CHECK(UncoveredFiles(outfit) == ONLY_TOP);
    }
}

TEST(GarmentsStayUnderABeltOrPlainTabard) {
    RetailItemDisplay belt = Worn({ { 4, Both(731) }, { 5, Both(732) } });
    RetailItemDisplay tabard = Worn({ { 3, Both(741) }, { 4, Both(742) } });
    Retail::WornOutfit outfit;
    outfit.items[Retail::WORN_BELT] = &belt;
    outfit.items[Retail::WORN_TABARD] = &tabard;

    CHECK(UncoveredFiles(outfit) == ALL_GARMENTS);
}

TEST(GarmentsStayUnderAnItemThatLacksTheSexsTexture) {
    RetailItemDisplay maleOnly = Worn({ { 3, { 711, 0 } }, { 5, { 721, 0 } } });
    Retail::WornOutfit outfit;
    outfit.items[Retail::WORN_CHEST] = &maleOnly;

    CHECK(UncoveredFiles(outfit, 1) == ALL_GARMENTS);
    CHECK(UncoveredFiles(outfit, 0) == std::vector<uint32_t> { 501 });
}

TEST(GarmentsTopGoesUnderAGuildDesign) {
    Retail::GuildFiles guild = {};
    guild[3] = { 801, 802, 803 };
    Retail::WornOutfit outfit;
    outfit.guild = &guild;

    CHECK(UncoveredFiles(outfit) == ONLY_BOTTOM);
}
