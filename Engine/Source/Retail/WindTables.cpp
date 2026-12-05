#include "Engine/Source/Retail/WindTables.h"
#include <cstring>
#include <vector>

namespace Retail {

static float Float(uint32_t bits) {
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

static void Floats(const Db2Row& row, size_t column, float (&out)[3]) {
    std::vector<uint32_t> values = row.Values(column);
    for (size_t i = 0; i < 3; i++) {
        out[i] = i < values.size() ? Float(values[i]) : 0.0f;
    }
}

bool ReadWindTables(const Db2Table& windSettings, const Db2Table& weather, const Db2Table& areas, M2Wind::Tables& out, std::string& error) {
    if (!KnownLayout(windSettings, WIND_SETTINGS_LAYOUT, "WindSettings", error) || !KnownLayout(weather, WEATHER_LAYOUT, "Weather", error)
        || !KnownLayout(areas, AREA_TABLE_LAYOUT, "AreaTable", error)) {
        return false;
    }

    namespace C = WindSettingsColumn;
    for (size_t r = 0; r < windSettings.RowCount(); r++) {
        Db2Row row = windSettings.ReadRow(r);
        M2Wind::WindRow wind;
        wind.id = windSettings.RowId(r);
        Floats(row, C::BASE_DIR, wind.baseDir);
        Floats(row, C::VARIANCE_DIR, wind.varianceDir);
        Floats(row, C::MAX_STEP_DIR, wind.maxStepDir);
        wind.baseMag = Float(row.Value(C::BASE_MAG));
        wind.varianceMagOver = Float(row.Value(C::VARIANCE_MAG_OVER));
        wind.varianceMagUnder = Float(row.Value(C::VARIANCE_MAG_UNDER));
        wind.maxStepMag = Float(row.Value(C::MAX_STEP_MAG));
        wind.frequency = Float(row.Value(C::FREQUENCY));
        wind.duration = Float(row.Value(C::DURATION));
        wind.flags = row.Value(C::FLAGS);
        out.AddRow(wind);
    }
    for (size_t r = 0; r < weather.RowCount(); r++) {
        out.AddWeather(weather.RowId(r), weather.Value(r, WEATHER_WIND_SETTINGS));
    }
    for (size_t r = 0; r < areas.RowCount(); r++) {
        Db2Row row = areas.ReadRow(r);
        out.AddArea(areas.RowId(r), row.Value(AREA_WIND_SETTINGS), row.Value(AREA_PARENT));
    }
    return true;
}

}
