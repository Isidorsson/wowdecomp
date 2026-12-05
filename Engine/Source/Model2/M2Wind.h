// SPDX-License-Identifier: GPL-3.0-or-later
// The wind the model physics blows with, ported from wxl-modern-m2 wind/Wind.hpp (dev d63e6d52): the walk of
// ModernM2/wind/Field.hpp, stepped once a frame on the main thread and read from any thread. For now the built-in
// breeze alone (WindSettings.db2 row 1's numbers); retail's WindSettings, Weather and AreaTable rows come later.
// Axes are the world's (x, y on the ground, z up), speeds in yards a second, the direction where the air goes.

#ifndef ENGINE_SOURCE_MODEL2_M2WIND_H
#define ENGINE_SOURCE_MODEL2_M2WIND_H

namespace M2Wind {

struct Config {
    bool on = true;
    float speedScale = 1.0f;      // the row's BaseMag to yards a second
    float gustWave = 0.3f;        // the travelling gusts' amplitude, of the speed
    float gustWavelength = 12.0f; // their length along the wind, in yards
    float forceSpeed = -1.0f;     // a fixed speed (yards a second); < 0: the field's
    float forceHeading = 0.0f;    // its heading, degrees (0: +x, 90: +y)
};

void Configure(const Config& config);
const Config& Current();
void SetOn(bool on);

// Once a frame on the main thread: the walk stepped by dt seconds, the state published; the minute's line.
void Frame(float dt);

// The wind at a world point (any thread): velocity in yards a second, the zone's with its travelling gusts. False
// before the first frame or when off.
bool At(double x, double y, double z, float (&velocity)[3]);

}

#endif
