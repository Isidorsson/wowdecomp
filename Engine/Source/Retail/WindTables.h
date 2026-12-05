#ifndef ENGINE_SOURCE_RETAIL_WINDTABLES_H
#define ENGINE_SOURCE_RETAIL_WINDTABLES_H

#include "Engine/Source/Model2/M2WindTables.h"
#include "Engine/Source/Retail/Db2Table.h"
#include <cstdint>
#include <string>

namespace Retail {

// Retail's wind tables (12.1.7 layouts, WoWDBDefs), read for the model physics' wind (Engine/Source/Model2/M2Wind.h).
constexpr uint32_t WIND_SETTINGS_FDID = 943871;
constexpr uint32_t WEATHER_FDID = 1343311;
constexpr uint32_t AREA_TABLE_FDID = 1353545;
constexpr uint32_t WIND_SETTINGS_LAYOUT = 0xCF880AC0;
constexpr uint32_t WEATHER_LAYOUT = 0x1628B83C;
constexpr uint32_t AREA_TABLE_LAYOUT = 0x9995B797;

// Physical columns (the noninline id left out).
namespace WindSettingsColumn {
constexpr size_t BASE_DIR = 0;
constexpr size_t VARIANCE_DIR = 1;
constexpr size_t MAX_STEP_DIR = 2;
constexpr size_t BASE_MAG = 3;
constexpr size_t VARIANCE_MAG_OVER = 4;
constexpr size_t VARIANCE_MAG_UNDER = 5;
constexpr size_t MAX_STEP_MAG = 6;
constexpr size_t FREQUENCY = 7;
constexpr size_t DURATION = 8;
constexpr size_t FLAGS = 9;
}
constexpr size_t WEATHER_WIND_SETTINGS = 7;
constexpr size_t AREA_PARENT = 3;
constexpr size_t AREA_WIND_SETTINGS = 20;

// The three tables' wind rows into out. False, with why, for a table whose layout is not the 12.1.7 one.
bool ReadWindTables(const Db2Table& windSettings, const Db2Table& weather, const Db2Table& areas, M2Wind::Tables& out, std::string& error);

}

#endif
