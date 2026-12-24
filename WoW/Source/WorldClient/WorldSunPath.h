#ifndef WOW_SOURCE_WORLDCLIENT_WORLDSUNPATH_H
#define WOW_SOURCE_WORLDCLIENT_WORLDSUNPATH_H

#include <algorithm>
#include <cmath>

// The paths of the sun and moons for WorldSun.h, and which way the light goes. Plain maths that needs nothing of the
// game. Times are parts of a day (0 to 1), angles are degrees, +x is north, +y is west and +z is up; an azimuth goes
// from north over west (90) and south (180) to east (270).
namespace WorldSunPath {
struct Dir {
    float x;
    float y;
    float z;
};

// A circle through the east and west points (turned by m_turn), leaning so that its top is m_peak high in the south.
struct Path {
    float m_rise;
    float m_top;
    float m_set;
    float m_peak;
    float m_turn;
};

// The light bands change from day to night colours from 21:00 to 22:00, and back from 3:00 to 6:00. The sun and moon
// change over in the middle of that, so that sunlight is not blue and moonlight not orange.
static const Path SUN = { 5.25f / 24.0f, 12.0f / 24.0f, 21.0f / 24.0f, 55.0f, 0.0f };
static const Path MOON = { 21.3333f / 24.0f, 1.0417f / 24.0f, 4.75f / 24.0f, 50.0f, 0.0f };
// In parts of its own period, which is not a day.
static const Path MOON2 = { 0.93f, 0.036f, 0.142f, 35.0f, -25.0f };

// The light never comes from lower than this.
static const float LOWEST = 8.0f;
// Degrees along the path from the horizon between which a body's light comes in.
static const float SUN_FROM = -2.0f;
static const float SUN_FULL = 10.0f;
static const float MOON_FROM = 2.0f;
static const float MOON_FULL = 12.0f;
// The light moves in this many steps a day, one each 10 seconds: 0.03 degrees for the sun and 0.07 for the moon.
static const float STEPS = 8640.0f;

static const float RADIAN = 0.017453293f;

inline float Smooth(float from, float to, float value) {
    float t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float Part(float value) {
    return value - std::floor(value);
}

// Where on its circle a body is: -90 rising, 0 at the top, 90 setting, on to 270 under the ground.
inline float Angle(const Path& path, float time) {
    float past = Part(time - path.m_rise);
    float top = Part(path.m_top - path.m_rise);
    float set = Part(path.m_set - path.m_rise);

    if (past < top) {
        return 90.0f * past / top - 90.0f;
    }

    if (past < set) {
        return 90.0f * (past - top) / (set - top);
    }

    return 90.0f + 180.0f * (past - set) / (1.0f - set);
}

// Degrees along the path above the horizon, negative below.
inline float Above(float angle) {
    return angle <= 90.0f ? 90.0f - std::fabs(angle) : std::max(90.0f - angle, angle - 270.0f);
}

inline Dir ToBody(const Path& path, float angle) {
    float side = std::sin(angle * RADIAN);
    float up = std::cos(angle * RADIAN);
    float south = up * std::cos(path.m_peak * RADIAN);
    float turnSin = std::sin(path.m_turn * RADIAN);
    float turnCos = std::cos(path.m_turn * RADIAN);
    return { -south * turnCos - side * turnSin, side * turnCos - south * turnSin, up * std::sin(path.m_peak * RADIAN) };
}

inline float Height(const Dir& dir) {
    return std::asin(std::clamp(dir.z, -1.0f, 1.0f)) / RADIAN;
}

inline float Azimuth(const Dir& dir) {
    float azimuth = std::atan2(dir.y, dir.x) / RADIAN;
    return azimuth < 0.0f ? azimuth + 360.0f : azimuth;
}

struct Light {
    // The way the light travels.
    Dir m_dir;
    // How much of the direct light is there: 0 while neither the sun nor the moon gives any.
    float m_share;
};

inline Light GetLight(float time) {
    float sunAbove = Above(Angle(SUN, time));
    float moonAbove = Above(Angle(MOON, time));
    Light light;
    light.m_share = std::max(Smooth(SUN_FROM, SUN_FULL, sunAbove), Smooth(MOON_FROM, MOON_FULL, moonAbove));

    float stepped = std::floor(Part(time) * STEPS) / STEPS;
    float sunAngle = Angle(SUN, stepped);
    float moonAngle = Angle(MOON, stepped);
    Dir sun = ToBody(SUN, sunAngle);
    Dir moon = ToBody(MOON, moonAngle);

    // 0 while the sun gives light and 1 while the moon does. In between there is no direct light, and the direction
    // swings over the south from one to the other: what blends indoor light toward it must not see a jump either.
    float sunGone = std::max(SUN_FROM - Above(sunAngle), 0.0f);
    float moonGone = std::max(MOON_FROM - Above(moonAngle), 0.0f);
    float toMoon = sunGone > 0.0f ? Smooth(0.0f, 1.0f, sunGone / (sunGone + moonGone)) : 0.0f;

    float azimuth = Azimuth(sun) + (Azimuth(moon) - Azimuth(sun)) * toMoon;
    float sunHeight = std::max(Height(sun), LOWEST);
    float moonHeight = std::max(Height(moon), LOWEST);
    float height = sunHeight + (moonHeight - sunHeight) * toMoon;
    float flat = std::cos(height * RADIAN);
    light.m_dir = { -flat * std::cos(azimuth * RADIAN), -flat * std::sin(azimuth * RADIAN), -std::sin(height * RADIAN) };
    return light;
}
}

#endif
