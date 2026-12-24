#include "WoW/Source/WorldClient/WorldSun.h"
#include <algorithm>
#include <cmath>
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/Types.h"
#include "Engine/Source/Tempest/CMath.h"
#include "WoW/Source/WorldClient/DayNight__DNInfo.h"
#include "WoW/Source/WorldClient/WorldSunPath.h"

// How far the sun and moons are from the camera, as in DayNight::SetPlanets.
static const float DISTANCE = 12.0f;
// The part of the direct light that stays as light from the whole sky while the sun and moon are away.
static const float AFTERGLOW = 0.25f;

static CVar* s_cvSun;
static CVar* s_cvTime;
static bool s_on;
static bool s_timeSet;
static float s_lastTime = -1.0f;
static WorldSunPath::Light s_light = { { 0.0f, 0.0f, -1.0f }, 1.0f };
static WorldSunPath::Dir s_sun;
static WorldSunPath::Dir s_moon;
static WorldSunPath::Dir s_moon2;

void WorldSunRegisterCVars() {
    s_cvSun = CVar::Register("worldSun", "Sun and moon cross the sky and light the world from where they stand", CVAR_FLAGS::CVAR_ARCHIVE, "0", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvTime = CVar::Register("worldSunTime", "Hour for the light and sky (0 - 24), -1: the game's clock", CVAR_FLAGS::CVAR_NONE, "-1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

float WorldSunShare() {
    return s_on ? s_light.m_share : 1.0f;
}

bool WorldSunIsOn() {
    return s_on;
}

int32_t WorldSunMinutes(int32_t clock) {
    return s_timeSet ? static_cast<int32_t>(DayNight::GetInfo()->m_timeOfDay) : clock;
}

void WorldSunBegin() {
    DayNight::DNInfo& info = *DayNight::GetInfo();
    bool on = s_cvSun && s_cvSun->m_intValue;
    float hours = s_cvTime ? s_cvTime->m_floatValue : -1.0f;
    s_timeSet = hours >= 0.0f;

    if (s_timeSet) {
        info.m_dayProgression = hours < 24.0f ? hours / 24.0f : 0.0f;
        info.m_timeOfDay = static_cast<uint32_t>(info.m_dayProgression * 1440.0f);
    } else {
        hours = -1.0f;
    }

    // The clouds are lit a few rows at a time: after a jump, all at once.
    if (on != s_on || hours != s_lastTime) {
        DayNight::g_clouds.m_fullUpdate = 1;
    }

    s_on = on;
    s_lastTime = hours;

    if (!on) {
        return;
    }

    float time = info.m_dayProgression;
    s_light = WorldSunPath::GetLight(time);
    s_sun = WorldSunPath::ToBody(WorldSunPath::SUN, WorldSunPath::Angle(WorldSunPath::SUN, time));
    s_moon = WorldSunPath::ToBody(WorldSunPath::MOON, WorldSunPath::Angle(WorldSunPath::MOON, time));

    double period = DayNight::g_planets.m_moon2.m_period > 0.0f ? DayNight::g_planets.m_moon2.m_period : 1.0;
    double cycles = (static_cast<double>(info.m_day) + time) / period;
    float cycle = static_cast<float>(cycles - std::floor(cycles));
    s_moon2 = WorldSunPath::ToBody(WorldSunPath::MOON2, WorldSunPath::Angle(WorldSunPath::MOON2, cycle));

    // The sky's glow at dawn and dusk lies 45 degrees minus this angle from north: put it under the sun.
    float face = 45.0f - WorldSunPath::Azimuth(s_sun);
    info.m_faceAngle = (face < 0.0f ? face + 360.0f : face) * WorldSunPath::RADIAN;
}

static uint8_t Scale(uint8_t value, float scale) {
    return static_cast<uint8_t>(std::min(value * scale + 0.5f, 255.0f));
}

static uint8_t Add(uint8_t value, uint8_t other, float scale) {
    return static_cast<uint8_t>(std::min(value + other * scale + 0.5f, 255.0f));
}

void WorldSunFade(DayNight::CurrentLight& bands) {
    if (!s_on || s_light.m_share >= 1.0f) {
        return;
    }

    float share = s_light.m_share;
    float glow = (1.0f - share) * AFTERGLOW;
    CImVector& ambient = bands.m_ambient;
    CImVector& diffuse = bands.m_diffuse;
    ambient.r = Add(ambient.r, diffuse.r, glow);
    ambient.g = Add(ambient.g, diffuse.g, glow);
    ambient.b = Add(ambient.b, diffuse.b, glow);
    diffuse.r = Scale(diffuse.r, share);
    diffuse.g = Scale(diffuse.g, share);
    diffuse.b = Scale(diffuse.b, share);
    // How dark the original's shadows are.
    bands.m_shadowOpacity.r = Scale(bands.m_shadowOpacity.r, share);
}

static C3Vector Place(const WorldSunPath::Dir& dir, const C3Vector& camera) {
    return C3Vector(dir.x * DISTANCE + camera.x, dir.y * DISTANCE + camera.y, dir.z * DISTANCE + camera.z);
}

// Larger near the horizon, as in DayNight::SetPlanets.
static float Size(const WorldSunPath::Dir& dir, float low, float high) {
    return low + (1.0f - low) * WorldSunPath::Smooth(0.0f, high, WorldSunPath::Height(dir));
}

void WorldSunPlace() {
    if (!s_on) {
        return;
    }

    DayNight::DNInfo& info = *DayNight::GetInfo();
    DayNight::DNPlanets& planets = DayNight::g_planets;
    info.m_light1.m_dir = C3Vector(s_light.m_dir.x, s_light.m_dir.y, s_light.m_dir.z);
    info.m_light0.m_dir = info.m_light1.m_dir;

    planets.m_sun.m_position = Place(s_sun, info.m_cameraPos);
    planets.m_sun.m_scale = Size(s_sun, 2.0f, 8.0f) * planets.m_sun.m_baseScale;
    DayNight::g_sunGlare.m_position = planets.m_sun.m_position;

    planets.m_moon.m_position = Place(s_moon, info.m_cameraPos);
    planets.m_moon.m_scale = Size(s_moon, 1.5f, 40.0f) * planets.m_moon.m_baseScale;
    DayNight::g_moonGlare.m_position = planets.m_moon.m_position;
    DayNight::g_moonGlare.m_scaleRange.m_l = planets.m_moon.m_scale;
    DayNight::g_moonGlare.m_scaleRange.m_h = planets.m_moon.m_scale;

    planets.m_moon2.m_position = Place(s_moon2, info.m_cameraPos);
    planets.m_moon2.m_scale = Size(s_moon2, 1.5f, 30.0f) * planets.m_moon2.m_baseScale;

    // The sun and moon have their colour by now. What still reads this is the shine on water and stone.
    CImVector& shine = info.m_bands.m_sunCloudColors[0];
    shine.r = Scale(shine.r, s_light.m_share);
    shine.g = Scale(shine.g, s_light.m_share);
    shine.b = Scale(shine.b, s_light.m_share);
}

float WorldSunGlare(const DayNight::DNPlanet* planet) {
    if (planet == &DayNight::g_planets.m_moon) {
        return WorldSunPath::Smooth(10.0f, 40.0f, WorldSunPath::Height(s_moon));
    }

    return WorldSunPath::Smooth(5.0f, 20.0f, WorldSunPath::Height(s_sun));
}
