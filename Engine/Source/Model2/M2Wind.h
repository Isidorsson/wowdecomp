// SPDX-License-Identifier: GPL-3.0-or-later
// The wind the model physics blows with, ported from wxl-modern-m2 wind/Wind.hpp (dev d63e6d52): the walk of
// ModernM2/wind/Field.hpp, stepped once a frame on the main thread and read from any thread. Its row is retail's
// (M2WindTables.h): the weather's, else the area's, else the default; the built-in breeze until the tables are read or
// when they cannot be. A weather that names no row of its own blows the area's harder (stormGain).
// Axes are the world's (x, y on the ground, z up), speeds in yards a second, the direction where the air goes.

#ifndef ENGINE_SOURCE_MODEL2_M2WIND_H
#define ENGINE_SOURCE_MODEL2_M2WIND_H

#include "Engine/Source/Model2/M2WindTables.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace M2Wind {

struct Config {
    bool on = true;
    float speedScale = 1.0f;      // the row's BaseMag to yards a second
    float stormGain = 2.0f;       // speed x (1 + gain x intensity) under a weather that names no row
    int32_t defaultSettings = 1;  // the WindSettings row where neither weather nor area names one
    float gustWave = 0.3f;        // the travelling gusts' amplitude, of the speed
    float gustWavelength = 12.0f; // their length along the wind, in yards
    float forceSpeed = -1.0f;     // a fixed speed (yards a second); < 0: the field's
    float forceHeading = 0.0f;    // its heading, degrees (0: +x, 90: +y)
};

void Configure(const Config& config);
const Config& Current();
void SetOn(bool on);

// Reads retail's tables (on a worker, from the first frame on): null and why when they cannot be read.
using TableLoader = std::function<std::shared_ptr<const Tables>(std::string& error)>;
void LoadTablesWith(TableLoader loader);

// The client's weather: the Weather row the server named (0: none), and a reader of the blended type (0 none, 1 rain,
// 2 snow, 3 sand) and intensity (0 to 1), asked once a frame.
using WeatherReader = bool (*)(uint32_t& type, float& intensity);
void SetWeather(uint32_t weatherId);
void SetWeatherReader(WeatherReader reader);

// The area the player is in: the subzone, else the zone.
void SetArea(uint32_t areaId);

// Once a frame on the main thread: the row picked, the walk stepped by dt seconds, the state published; the minute's
// line.
void Frame(float dt);

// The wind at a world point (any thread): velocity in yards a second, the zone's with its travelling gusts. False
// before the first frame or when off.
bool At(double x, double y, double z, float (&velocity)[3]);

}

#endif
