#include "Engine/Source/Retail/RetailGuildTabards.h"
#include "Tools/Tests/Check.h"
#include "Tools/Tests/Db2Fixtures.h"

using Retail::GuildDesign;
using Retail::GuildFiles;
using Retail::RetailGuildTabards;

// P3: guild tabard designs, as retail lists the classic (tier 0) files per torso section (component 3 upper, 4 lower).

// GuildTabardBackground: tier, component, file; the colour is the row's relation.
static FixtureTable Backgrounds() {
    return PlainTable(Retail::GUILD_TABARD_BACKGROUND_LAYOUT, { 1, 1, 1 },
        { { 1, { 0, 3, 905 } }, { 2, { 0, 4, 906 } }, { 3, { 2, 3, 999 } }, { 4, { 0, 3, 907 } } }, { 5, 5, 5, 6 });
}

// GuildTabardBorder: border, tier, component, file; the colour is the row's relation.
static FixtureTable Borders() {
    return PlainTable(Retail::GUILD_TABARD_BORDER_LAYOUT, { 1, 1, 1, 1 }, { { 1, { 2, 0, 3, 913 } }, { 2, { 2, 0, 3, 914 } } }, { 7, 8 });
}

// GuildTabardEmblem: component, colour, file; the emblem is the row's relation.
static FixtureTable Emblems() {
    return PlainTable(Retail::GUILD_TABARD_EMBLEM_LAYOUT, { 1, 1, 1 }, { { 1, { 3, 9, 923 } }, { 2, { 4, 9, 924 } }, { 3, { 3, 10, 925 } } }, { 40, 40, 40 });
}

static RetailGuildTabards Tabards() {
    FixtureTable backgrounds = Backgrounds();
    FixtureTable borders = Borders();
    FixtureTable emblems = Emblems();
    RetailGuildTabards tabards;
    std::string error;
    CHECK(tabards.Load(backgrounds, borders, emblems, error));
    return tabards;
}

TEST(GuildTabardsFindEachLayerFileOfADesignBySection) {
    GuildDesign design { 1, 5, 2, 7, 40, 9 };

    GuildFiles files = Tabards().Files(design);

    CHECK((files[3] == std::array<uint32_t, Retail::GUILD_LAYERS> { 905, 913, 923 }));
    CHECK((files[4] == std::array<uint32_t, Retail::GUILD_LAYERS> { 906, 0, 924 }));
    CHECK((files[0] == std::array<uint32_t, Retail::GUILD_LAYERS> {}));
}

TEST(GuildTabardsKeepToTheClassicTier) {
    GuildDesign design { 1, 5, 0, 0, 0, 0 };

    CHECK(Tabards().Files(design)[3][Retail::GUILD_BACKGROUND] == 905);
    design.background = 6;
    CHECK(Tabards().Files(design)[3][Retail::GUILD_BACKGROUND] == 907);
}

TEST(GuildTabardsRefuseAnUnknownLayout) {
    FixtureTable backgrounds = PlainTable(0x12345678, { 1, 1, 1 }, { { 1, { 0, 3, 905 } } });
    FixtureTable borders = Borders();
    FixtureTable emblems = Emblems();
    RetailGuildTabards tabards;
    std::string error;

    CHECK(!tabards.Load(backgrounds, borders, emblems, error));
    CHECK(!error.empty());
}
