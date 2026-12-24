#ifndef WOW_SOURCE_WORLDCLIENT_WORLDSUN_H
#define WOW_SOURCE_WORLDCLIENT_WORLDSUN_H

#include <cstdint>

namespace DayNight {
class CurrentLight;
struct DNPlanet;
}

// Not in the original: a sun and moon that cross the sky from east to west, and light the world from where they stand.
// The original has both rise and set at one spot in the north-west, and lights from there day and night.
//
//   worldSun      0 or 1
//   worldSunTime  0 to 24, -1 for the game's clock   the hour for light and sky only, for tests and screenshots
//
// The light's direction and colour are where they always were: DayNight::GetInfo()->m_light1 and CMap::s_mapLight. The
// direction moves in small steps, so that shadow maps lie still between them, and never comes from below 8 degrees.
// From the sun's last light to the moon's first there is none: WorldSunShare fades out, and the direction turns.

// Registers the CVars (from ClientRegisterConsoleCommands). They are read each frame: a change shows at once.
void WorldSunRegisterCVars();

// How much of the zone's direct light there is, 0 to 1: always 1 with worldSun 0. It is in the light's colours already;
// shadows that darken more than the direct light have to fade with it.
float WorldSunShare();

// For DayNight.cpp, in the order of a frame.

// Puts worldSunTime in the place of the clock and works out where everything stands.
void WorldSunBegin();
bool WorldSunIsOn();
// The game's minutes of the day, or those of worldSunTime.
int32_t WorldSunMinutes(int32_t clock);
// The part of the bands that the sun or moon gives, before anything is made from them.
void WorldSunFade(DayNight::CurrentLight& bands);
// The light's direction, the sun and moons, and their glares.
void WorldSunPlace();
// A glare's strength for the height of its sun or moon.
float WorldSunGlare(const DayNight::DNPlanet* planet);

#endif
