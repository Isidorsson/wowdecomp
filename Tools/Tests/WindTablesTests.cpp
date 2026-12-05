#include "Engine/Source/Retail/WindTables.h"
#include "Tools/Tests/Check.h"
#include "Tools/Tests/Db2Fixtures.h"
#include <cstring>

// The model physics' wind blows by retail's rows: the weather's, else the area's or its parents', else the default,
// else the built-in breeze.

using Retail::ReadWindTables;

static uint32_t Bits(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// A WindSettings row: BaseDir, VarianceDir and MaxStepDir (3 each), then BaseMag, over, under, MaxStepMag, Frequency,
// Duration and Flags.
static Db2Row Wind(uint32_t id, float baseMag) {
    return { id, { Bits(0), Bits(1), Bits(0), Bits(0.1f), Bits(0.25f), Bits(0.05f), Bits(0.05f), Bits(0.05f), Bits(0.05f),
        Bits(baseMag), Bits(6), Bits(5), Bits(1), Bits(0), Bits(0), 0 } };
}

static FixtureTable WindSettings(const std::vector<Db2Row>& rows) {
    return PlainTable(Retail::WIND_SETTINGS_LAYOUT, { 3, 3, 3, 1, 1, 1, 1, 1, 1, 1 }, rows);
}

static FixtureTable Weather(const std::vector<std::pair<uint32_t, uint32_t>>& winds) {
    std::vector<Db2Row> rows;
    for (const auto& [id, wind] : winds) {
        std::vector<uint32_t> columns(Retail::WEATHER_WIND_SETTINGS + 1, 0);
        columns[Retail::WEATHER_WIND_SETTINGS] = wind;
        rows.push_back({ id, columns });
    }
    return PlainTable(Retail::WEATHER_LAYOUT, std::vector<uint32_t>(Retail::WEATHER_WIND_SETTINGS + 1, 1), rows);
}

struct Area {
    uint32_t id;
    uint32_t parent;
    uint32_t wind;
};

static FixtureTable Areas(const std::vector<Area>& areas) {
    std::vector<Db2Row> rows;
    for (const Area& area : areas) {
        std::vector<uint32_t> columns(Retail::AREA_WIND_SETTINGS + 1, 0);
        columns[Retail::AREA_PARENT] = area.parent;
        columns[Retail::AREA_WIND_SETTINGS] = area.wind;
        rows.push_back({ area.id, columns });
    }
    return PlainTable(Retail::AREA_TABLE_LAYOUT, std::vector<uint32_t>(Retail::AREA_WIND_SETTINGS + 1, 1), rows);
}

static M2Wind::Tables Read(const std::vector<Db2Row>& winds, const std::vector<std::pair<uint32_t, uint32_t>>& weathers, const std::vector<Area>& areas) {
    M2Wind::Tables tables;
    std::string error;
    bool read = ReadWindTables(WindSettings(winds), Weather(weathers), Areas(areas), tables, error);
    CHECK(read);
    if (!read) {
        std::printf("    (%s)\n", error.c_str());
    }
    return tables;
}

TEST(WindRowsAreReadWithTheirFloats) {
    M2Wind::Tables tables = Read({ Wind(1, 5.0f), Wind(7, 12.5f) }, {}, {});
    const M2Wind::WindRow* row = tables.Row(7);

    CHECK(tables.WindRows() == 2);
    CHECK(row && row->baseMag == 12.5f && row->baseDir[1] == 1.0f && row->varianceDir[1] == 0.25f && row->varianceMagOver == 6.0f
        && row->varianceMagUnder == 5.0f && row->maxStepMag == 1.0f);
}

TEST(WindWeatherRowComesFirst) {
    M2Wind::Tables tables = Read({ Wind(1, 5), Wind(2, 8), Wind(3, 20) }, { { 40, 3 } }, { { 12, 0, 2 } });

    M2Wind::Choice choice = tables.Pick(40, 12, 1);
    CHECK(choice.row == 3 && choice.source == M2Wind::Source::Weather);
}

TEST(WindAreaRowIsItsOwnOrItsParents) {
    M2Wind::Tables tables = Read({ Wind(1, 5), Wind(2, 8) }, {}, { { 12, 0, 2 }, { 87, 12, 0 }, { 300, 87, 0 } });

    CHECK(tables.Pick(0, 12, 1).row == 2 && tables.Pick(0, 12, 1).source == M2Wind::Source::Area);
    CHECK(tables.Pick(0, 300, 1).row == 2);
    CHECK(tables.Areas() == 3 && tables.AreasWithWind() == 1);
}

TEST(WindFallsBackToTheDefaultThenTheBreeze) {
    M2Wind::Tables tables = Read({ Wind(1, 5) }, { { 40, 9 } }, { { 12, 0, 9 } });

    M2Wind::Choice choice = tables.Pick(40, 12, 1);
    CHECK(choice.row == 1 && choice.source == M2Wind::Source::Default);
    CHECK(tables.Pick(40, 12, 0).row == 0);
    CHECK(tables.Pick(0, 0, 5).row == 0);
}

TEST(WindIdsNamingNoRowAreCounted) {
    M2Wind::Tables tables = Read({ Wind(1, 5), Wind(2, 8) }, { { 40, 2 }, { 41, 9 } }, { { 12, 0, 1 }, { 13, 0, 7 }, { 14, 12, 0 } });

    CHECK(tables.UnresolvedIds() == 2);
}

TEST(WindWeatherCountsOnlyWhileItShows) {
    CHECK(M2Wind::ShownWeather(40, 1) == 40);
    CHECK(M2Wind::ShownWeather(40, 0) == 0);
}

TEST(WindStormBlowsTheAreasRowHarder) {
    CHECK(M2Wind::StormScale(M2Wind::Source::Area, 1.0f, 2.0f) == 3.0f);
    CHECK(M2Wind::StormScale(M2Wind::Source::Default, 0.5f, 2.0f) == 2.0f);
    CHECK(M2Wind::StormScale(M2Wind::Source::Weather, 1.0f, 2.0f) == 1.0f);
    CHECK(M2Wind::StormScale(M2Wind::Source::Area, 4.0f, -1.0f) == 1.0f);
    CHECK(M2Wind::StormScale(M2Wind::Source::Area, 4.0f, 2.0f) == 3.0f);
}

TEST(WindAreaWalkStopsAfterEightParents) {
    std::vector<Area> chain = { { 1, 0, 2 } };
    for (uint32_t id = 2; id <= 10; id++) {
        chain.push_back({ id, id - 1, 0 });
    }
    M2Wind::Tables tables = Read({ Wind(2, 8) }, {}, chain);

    CHECK(tables.AreaRow(8) == 2);
    CHECK(tables.AreaRow(10) == 0);
}

TEST(WindTablesOfAnotherLayoutAreRefused) {
    M2Wind::Tables tables;
    std::string error;
    FixtureTable other = PlainTable(0x12345678, { 1 }, {});

    CHECK(!ReadWindTables(other, Weather({}), Areas({}), tables, error) && error.find("WindSettings") != std::string::npos);
}
