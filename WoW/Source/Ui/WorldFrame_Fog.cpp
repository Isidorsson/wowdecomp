#include "WoW/Source/Ui/WorldFrame_Fog.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/Types.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Model2/M2Light.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Os/Time.h"
#include "Engine/Source/Tempest/C2Vector.h"
#include "Engine/Source/Tempest/C3Vector.h"
#include "Engine/Source/Tempest/CMath.h"
#include "WoW/Source/DB/DBClient/DBClient.h"
#include "WoW/Source/DB/Rec/AreaTableRec.h"
#include "WoW/Source/Object/ObjectClient/Player_C.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/WorldClient/DayNight__DNInfo.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapArea.h"
#include "WoW/Source/WorldClient/MapChunk.h"
#include "WoW/Source/WorldClient/MapObj.h"
#include "WoW/Source/WorldClient/MapObjDef.h"
#include "WoW/Source/WorldClient/MapObjGroup.h"
#include "WoW/Source/WorldClient/World.h"
#include "WoW/Source/WorldClient/WorldConstants.h"
#include "WoW/Source/WorldClient/WorldShadow.h"

// After this many seconds without fog, or a jump of this many yards, all of it starts anew.
static const float FRESH_SECONDS = 2.0f;
static const float FRESH_YARDS = 100.0f;
// The seconds between two looks at the ground, the area and the roof.
static const float LOOK_SECONDS = 0.25f;
// How fast the values follow what was found, in seconds.
static const float FOOT_SECONDS = 4.0f;
static const float MOOD_SECONDS = 4.0f;
static const float INDOOR_SECONDS = 1.0f;
// The clock starts over after this many seconds, for the program's floats.
static const float CLOCK_SECONDS = 14400.0f;
// A building at least this wide is a city: its streets are the ground, and not the terrain under them.
static const float CITY_RADIUS = 150.0f;

static CVar* s_cvFog;
static CVar* s_cvDensity;
static CVar* s_cvGround;
static CVar* s_cvBeams;
static CVar* s_cvLamps;
static CVar* s_cvQuality;

// ------------------------------------------------------------ Zones

// What a zone does to the fog; 1 leaves a value as it is. dawn and night count for the hours around sunrise and the dark.
struct Mood {
    float density;
    float ground;
    float patches;
    float beams;
    float dawn;
    float night;
    float tint[3];
};
static const uint32_t MOOD_VALUES = sizeof(Mood) / sizeof(float);

static const Mood s_plain = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, { 1.0f, 1.0f, 1.0f } };

// By AreaTable.dbc id. An area without a line takes its parent's.
static const struct {
    int32_t area;
    Mood mood;
} s_moods[] = {
    { 10, { 1.4f, 1.5f, 1.2f, 0.8f, 1.2f, 1.6f, { 0.92f, 0.98f, 1.04f } } },   // Duskwood
    { 12, { 0.8f, 0.9f, 1.0f, 1.1f, 1.4f, 0.8f, { 1.03f, 1.01f, 0.96f } } },   // Elwynn Forest
    { 11, { 1.2f, 1.8f, 1.1f, 0.9f, 1.1f, 1.1f, { 0.97f, 1.02f, 1.00f } } },   // Wetlands
    { 15, { 1.3f, 1.8f, 1.2f, 0.9f, 1.1f, 1.2f, { 0.96f, 1.02f, 0.97f } } },   // Dustwallow Marsh
    { 148, { 1.3f, 1.4f, 1.0f, 0.9f, 1.1f, 1.2f, { 0.95f, 0.99f, 1.05f } } },  // Darkshore
    { 85, { 1.3f, 1.3f, 1.1f, 0.8f, 1.1f, 1.3f, { 0.97f, 1.02f, 0.96f } } },   // Tirisfal Glades
    { 331, { 1.0f, 1.2f, 1.0f, 1.5f, 1.1f, 1.0f, { 1.00f, 0.98f, 1.04f } } },  // Ashenvale
    { 40, { 0.6f, 0.3f, 0.8f, 1.0f, 1.0f, 0.9f, { 1.06f, 1.01f, 0.91f } } },   // Westfall
    { 17, { 0.6f, 0.2f, 0.8f, 1.0f, 1.0f, 0.8f, { 1.06f, 1.00f, 0.90f } } },   // The Barrens
    { 14, { 0.35f, 0.1f, 0.7f, 0.8f, 0.8f, 0.8f, { 1.06f, 0.99f, 0.90f } } },  // Durotar
    { 440, { 0.35f, 0.05f, 0.7f, 0.8f, 0.8f, 0.7f, { 1.06f, 1.00f, 0.91f } } }, // Tanaris
    { 618, { 0.6f, 0.6f, 0.9f, 1.0f, 1.0f, 0.9f, { 0.97f, 1.00f, 1.05f } } },  // Winterspring
    { 1, { 0.6f, 0.6f, 0.9f, 1.0f, 1.1f, 0.9f, { 0.97f, 1.00f, 1.05f } } },    // Dun Morogh
};

static const Mood& FindMood(int32_t areaId) {
    // Areas are nested a few deep at most.
    for (int32_t depth = 0; areaId && depth < 8; depth++) {
        for (const auto& line : s_moods) {
            if (line.area == areaId) {
                return line.mood;
            }
        }

        const AreaTableRec* area = g_areaTableDB.GetRecord(areaId);
        areaId = area ? area->m_parentAreaID : 0;
    }

    return s_plain;
}

// ------------------------------------------------------------ Hours

// The fog through the day: what the even fog takes over the way to the zone's fog end, what a yard of the ground mist
// takes at its foot, and how strongly the sun or moon lights it. The game's sun rises at 5:30 and sets at 21:30.
struct Hour {
    float hour;
    float even;
    float ground;
    float beams;
};

static const Hour s_hours[] = {
    { 0.0f, 0.30f, 0.0050f, 0.45f },
    { 4.0f, 0.34f, 0.0060f, 0.45f },
    { 6.0f, 0.42f, 0.0080f, 1.00f },
    { 8.0f, 0.28f, 0.0045f, 1.00f },
    { 11.0f, 0.16f, 0.0008f, 0.70f },
    { 16.0f, 0.16f, 0.0008f, 0.70f },
    { 20.0f, 0.28f, 0.0030f, 1.00f },
    { 21.5f, 0.32f, 0.0045f, 0.80f },
    { 24.0f, 0.30f, 0.0050f, 0.45f },
};

static float Lerp(float from, float to, float t) {
    return from + (to - from) * t;
}

static float Smooth(float low, float high, float value) {
    const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static Hour HourAt(float hour) {
    const uint32_t last = sizeof(s_hours) / sizeof(s_hours[0]) - 1;
    uint32_t i = 0;

    while (i + 1 < last && hour >= s_hours[i + 1].hour) {
        i++;
    }

    const Hour& a = s_hours[i];
    const Hour& b = s_hours[i + 1];
    const float t = std::clamp((hour - a.hour) / (b.hour - a.hour), 0.0f, 1.0f);
    return { hour, Lerp(a.even, b.even, t), Lerp(a.ground, b.ground, t), Lerp(a.beams, b.beams, t) };
}

// ------------------------------------------------------------ Place

static uint32_t s_lastMs;
static float s_lookTimer;
static float s_clock;
static float s_windAngle;
static int32_t s_map = -1;
static C3Vector s_center;
static bool s_footKnown;
static float s_footTarget;
static float s_heightTarget;
static float s_foot;
static float s_height;
static float s_outdoors;
static bool s_indoors;
static const Mood* s_moodTarget = &s_plain;
static Mood s_mood = s_plain;

// The terrain's height or that of the water on it; false where there is a hole or nothing is loaded.
static bool TerrainHeight(float x, float y, float& height) {
    const C2Vector cell(-(y - HALF_WORLD_SIZE) * OO_COORD_TO_SUBCHUNK, -(x - HALF_WORLD_SIZE) * OO_COORD_TO_SUBCHUNK);
    const int32_t cellX = CMath::fint_(cell.x - 0.5f);
    const int32_t cellY = CMath::fint_(cell.y - 0.5f);
    CMapArea* area = CMap::GetAreaForCell(cellX, cellY);

    if (!area || area->m_asyncObject) {
        return false;
    }

    CMapChunk* chunk = area->GetChunkForCell(cellX, cellY);

    if (!chunk) {
        return false;
    }

    C3Vector pos(x, y, 0.0f);
    float ground;
    float water;
    const bool hasGround = CMap::GetHeightTerrain(chunk, pos, cellX, cellY, &ground);
    const bool hasWater = chunk->GetLiquidHeight(cell, &water);

    if (hasGround && hasWater) {
        height = std::max(ground, water);
    } else if (hasGround || hasWater) {
        height = hasGround ? ground : water;
    }

    return hasGround || hasWater;
}

// The building whose floor is the first thing within @p range yards under @p at, if one is.
static bool FloorUnder(const C3Vector& at, float range, CMapObjDef*& building, CMapObjDefGroup*& room, float& height) {
    C3Vector start(at.x, at.y, at.z + 0.33f);
    C3Vector end(at.x, at.y, at.z - range);
    float distance = 1.0f;
    building = nullptr;
    room = nullptr;

    if (!CMap::VectorIntersect(&start, &end, WORLD_QUERY_WMO_COLLISION, MAPOBJ_FLAG_NO_HITTEST | MAPOBJ_FLAG_NO_DEPTH_SORT, &distance, nullptr, nullptr, &building, &room) || !building || !room) {
        return false;
    }

    height = start.z + (end.z - start.z) * distance;
    float terrain;
    return !TerrainHeight(at.x, at.y, terrain) || terrain > start.z || height >= terrain;
}

// Where mist would gather: the lower part of the land around, but not far below the ground right here, so that a cliff
// over the sea keeps its own. In a city it is the street. Without either the last height stays.
static void FindFoot(const C3Vector& center) {
    CMapObjDef* building;
    CMapObjDefGroup* room;
    float floor;

    if (FloorUnder(center, 400.0f, building, room, floor) && building->m_sphere.r >= CITY_RADIUS) {
        s_footTarget = floor;
        s_heightTarget = 5.0f;
        s_footKnown = true;
        return;
    }

    static const float RINGS[] = { 25.0f, 60.0f };
    static const uint32_t SPOKES = 8;
    float heights[1 + 2 * SPOKES];
    uint32_t count = 0;
    float here;
    const bool hasHere = TerrainHeight(center.x, center.y, here);

    if (hasHere) {
        heights[count++] = here;
    }

    for (float ring : RINGS) {
        for (uint32_t i = 0; i < SPOKES; i++) {
            const float angle = i * (6.2831853f / SPOKES);

            if (TerrainHeight(center.x + ring * std::cos(angle), center.y + ring * std::sin(angle), heights[count])) {
                count++;
            }
        }
    }

    if (!count) {
        return;
    }

    std::sort(heights, heights + count);
    const float low = heights[count / 4];
    const float high = heights[count * 3 / 4];
    s_footTarget = hasHere ? std::max(low, here - 15.0f) : low;
    s_heightTarget = 5.0f + std::clamp((high - low) * 0.25f, 0.0f, 7.0f);
    s_footKnown = true;
}

// Whether the camera is in a room, or in a dungeon and not in a part of it that lies in the open.
static bool CameraIndoors() {
    CMapObjDef* building = CWorldScene::s_viewerMapObjDef;

    if (!building || !building->m_owner) {
        return CMap::bDungeon != 0;
    }

    for (uint32_t i = 0; i < CWorldScene::s_viewerMapObjGroups.m_count; i++) {
        CMapObjGroup* group = building->m_owner->GetGroup(CWorldScene::s_viewerMapObjGroups.m_data[i], 0);

        if (group && !(group->m_flags & CMapObjGroup::MOGP_FLAGS::F_EXTERIOR_CLASSIFICATION_MASK)) {
            return true;
        }
    }

    return false;
}

static int32_t AreaAt(CGPlayer_C* player, const C3Vector& center, bool atPlayer) {
    uint32_t areaId = 0;

    if (atPlayer && CMap::QueryAreaId(player->m_worldObject, areaId)) {
        return static_cast<int32_t>(areaId);
    }

    return CMap::bDungeon ? 0 : CMap::QueryAreaIdTerrain(&center);
}

// ------------------------------------------------------------ Lamps

// Past these yards from the camera a lamp is not shown, and it gets weaker from the first on.
static const float LAMP_FADE_YARDS = 80.0f;
static const float LAMP_YARDS = 120.0f;
static const float LAMP_FADE_SECONDS = 0.4f;
// A model outside the picture is not updated: its lamp is kept this long, to be there when the camera turns back.
static const float LAMP_KEEP_SECONDS = 20.0f;
static const uint32_t MAX_KNOWN_LAMPS = 256;
// How many new lamps a frame are tested for a roof.
static const uint32_t MAX_ROOF_TESTS = 4;
// The number of a model's light; a building's have their place in its list.
static const uint32_t MODEL_LIGHT = 0xFFFFFFFF;

struct Lamp {
    const void* owner; // only to know it again: a model may be gone
    uint32_t index;
    C3Vector at;
    C3Vector color;
    float reach;
    C3Vector testedAt;
    bool tested;
    bool indoors;
    bool wanted;
    bool seen;
    float unseen;
    float fade;
    float score;
};

static Lamp s_lamps[MAX_KNOWN_LAMPS];
static uint32_t s_lampCount;

static float DistanceSquared(const C3Vector& a, const C3Vector& b) {
    const C3Vector d = a - b;
    return d.x * d.x + d.y * d.y + d.z * d.z;
}

static void SeeLamp(const void* owner, uint32_t index, const C3Vector& at, C3Vector color, float reach) {
    const float brightest = std::max({ color.x, color.y, color.z });

    if (!(brightest >= 0.08f) || !(reach > 1.0f)) {
        return;
    }

    if (brightest > 1.5f) {
        color = color * (1.5f / brightest);
    }

    Lamp* lamp = nullptr;

    for (uint32_t i = 0; i < s_lampCount; i++) {
        Lamp& known = s_lamps[i];

        if (known.owner == owner && known.index == index) {
            lamp = &known;
        } else if (index != MODEL_LIGHT && known.index == MODEL_LIGHT && DistanceSquared(known.at, at) < 6.0f) {
            // A building often has a light of its own where one of its lamp models stands.
            return;
        }
    }

    // A jump: another model in the same memory.
    if (lamp && DistanceSquared(lamp->at, at) > 100.0f) {
        *lamp = {};
    } else if (!lamp) {
        if (s_lampCount == MAX_KNOWN_LAMPS) {
            return;
        }

        lamp = &s_lamps[s_lampCount++];
        *lamp = {};
    }

    lamp->owner = owner;
    lamp->index = index;
    lamp->at = at;
    lamp->color = color;
    lamp->reach = reach;
    lamp->seen = true;
    lamp->unseen = 0.0f;
}

// The point lights of models, with those of spells and torches in hands: the scene links the lit ones into its grid,
// and stamps those whose model it updated this frame.
static void SeeModelLights(const C3Vector& camera) {
    CM2Scene* scene = World::s_m2Scene;

    if (!scene || !scene->m_lightGrid) {
        return;
    }

    for (uint32_t cell = 0; cell < 64 * 64; cell++) {
        for (const CM2Light* light = scene->m_lightGrid[cell]; light; light = light->m_lightNext) {
            if (!light->m_visible || light->m_type != M2LIGHT_POINT || (light->m_scene && light->m_stamp != scene->m_frameStamp) || DistanceSquared(light->m_pos, camera) > LAMP_YARDS * LAMP_YARDS) {
                continue;
            }

            // All of them fall off alike, whatever reach the model's file gives: a brighter one is seen farther.
            const float brightest = std::max({ light->m_dirColor.x, light->m_dirColor.y, light->m_dirColor.z });
            SeeLamp(light, MODEL_LIGHT, light->m_pos, light->m_dirColor, std::clamp(4.0f + 6.0f * brightest, 4.0f, 14.0f));
        }
    }
}

// The lights in buildings' files, which are in the building's own space.
static void SeeBuildingLights(const C3Vector& camera) {
    for (CMapObjDef* def = CMap::mapObjDefHash.m_fulllist.Head(); def; def = CMap::mapObjDefHash.m_fulllist.Next(def)) {
        const CMapObj* owner = def->m_owner;

        if ((def->m_flags & (MAPOBJ_FLAG_DISABLED | MAPOBJ_FLAG_NO_HITTEST)) || !owner || !owner->m_isGroupLoaded || !owner->m_lightList || owner->m_ligtsCount <= 0) {
            continue;
        }

        const float within = LAMP_YARDS + def->m_sphere.r;

        if (DistanceSquared(def->m_sphere.c, camera) > within * within) {
            continue;
        }

        for (int32_t i = 0; i < owner->m_ligtsCount; i++) {
            const SMOLight& light = owner->m_lightList[i];

            // The wide ones light a whole hall or yard and have no lamp.
            if (light.m_type != SMOLight::OMNI_LGT || light.m_attenEnd > 40.0f) {
                continue;
            }

            const C3Vector at = light.m_position * def->m_mat;

            if (DistanceSquared(at, camera) > LAMP_YARDS * LAMP_YARDS) {
                continue;
            }

            const float scale = light.m_intensity * (1.0f / 255.0f);
            SeeLamp(def, i, at, C3Vector(light.m_color.r * scale, light.m_color.g * scale, light.m_color.b * scale), std::clamp(light.m_attenEnd * 0.6f, 4.0f, 14.0f));
        }
    }
}

// Whether the floor under a lamp is a room's: its glow would show through the walls.
static bool LampIndoors(const C3Vector& at) {
    CMapObjDef* building;
    CMapObjDefGroup* room;
    float height;
    return FloorUnder(at, 100.0f, building, room, height) && (room->m_flags & MAPOBJ_FLAG_INTERIOR);
}

static uint32_t GatherLamps(const C3Vector& camera, const C3Vector& look, float seconds, float strength, GxWorldFogLamp (&out)[GxWorldFog::MAX_LAMPS]) {
    for (uint32_t i = 0; i < s_lampCount; i++) {
        s_lamps[i].seen = false;
    }

    SeeModelLights(camera);
    SeeBuildingLights(camera);
    uint32_t tests = 0;
    uint32_t order[MAX_KNOWN_LAMPS];
    uint32_t count = 0;

    for (uint32_t i = 0; i < s_lampCount;) {
        Lamp& lamp = s_lamps[i];
        const C3Vector to = lamp.at - camera;
        const float distance = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
        bool lit = lamp.seen;

        if (!lamp.seen) {
            // In the picture and not updated means that it is out or gone.
            const bool inView = to.x * look.x + to.y * look.y + to.z * look.z > 0.5f * distance;
            lamp.unseen += seconds;
            lit = !inView && lamp.unseen < LAMP_KEEP_SECONDS && distance < LAMP_YARDS;
        }

        if (lit && (!lamp.tested || DistanceSquared(lamp.at, lamp.testedAt) > 4.0f) && tests < MAX_ROOF_TESTS) {
            tests++;
            lamp.tested = true;
            lamp.testedAt = lamp.at;
            lamp.indoors = LampIndoors(lamp.at);
        }

        lamp.wanted = false;
        lit = lit && lamp.tested && !lamp.indoors;
        lamp.score = lit ? std::max({ lamp.color.x, lamp.color.y, lamp.color.z }) * lamp.reach * lamp.reach / (distance * distance + 100.0f) : 0.0f;

        if (!lamp.seen && !lit && lamp.fade <= 0.0f) {
            lamp = s_lamps[--s_lampCount];
            continue;
        }

        order[count++] = i++;
    }

    // The best get the places, with a few left for those that are going out.
    std::sort(order, order + count, [](uint32_t a, uint32_t b) { return s_lamps[a].score > s_lamps[b].score; });
    const uint32_t places = GxWorldFog::MAX_LAMPS - 8;

    for (uint32_t i = 0; i < count && i < places; i++) {
        s_lamps[order[i]].wanted = s_lamps[order[i]].score > 0.0f;
    }

    const float step = seconds / LAMP_FADE_SECONDS;
    uint32_t shown = 0;

    for (uint32_t i = 0; i < count; i++) {
        Lamp& lamp = s_lamps[order[i]];
        lamp.fade = std::clamp(lamp.fade + (lamp.wanted ? step : -step), 0.0f, 1.0f);
        const float scale = strength * lamp.fade * (1.0f - Smooth(LAMP_FADE_YARDS, LAMP_YARDS, std::sqrt(DistanceSquared(lamp.at, camera))));

        if (scale > 0.0f && shown < GxWorldFog::MAX_LAMPS) {
            out[shown].at = lamp.at;
            out[shown].reach = lamp.reach;
            out[shown].color = lamp.color * scale;
            shown++;
        }
    }

    return shown;
}

// ------------------------------------------------------------ Fog

static CVar* RegisterFog(const char* name, const char* help, const char* value) {
    return CVar::Register(name, help, CVAR_FLAGS::CVAR_ARCHIVE, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

void WorldFogRegisterCVars() {
    s_cvFog = RegisterFog("worldFog", "Fog that lies in the world and is lit (Vulkan only)", "0");
    s_cvDensity = RegisterFog("worldFogDensity", "World fog: how thick the air is (0 - 1)", "0.5");
    s_cvGround = RegisterFog("worldFogGround", "World fog: the mist on low ground (0 - 1)", "0.5");
    s_cvBeams = RegisterFog("worldFogBeams", "World fog: how strongly the sun and moon light it (0 - 1)", "0.6");
    s_cvLamps = RegisterFog("worldFogLamps", "World fog: lamps and fires light it", "1");
    s_cvQuality = RegisterFog("worldFogQuality", "World fog: 0 low, 1 medium, 2 high", "1");
}

static C3Vector Color(const CImVector& color) {
    return C3Vector(color.r * (1.0f / 255.0f), color.g * (1.0f / 255.0f), color.b * (1.0f / 255.0f));
}

// Moves the clock and what follows the place: the foot of the mist, the zone's mood and the way in and out of rooms.
static float UpdatePlace(CGPlayer_C* player, const C3Vector& camera) {
    // The camera of a cinematic can be far from the player.
    const C3Vector playerPos = player->GetPosition();
    const bool atPlayer = DistanceSquared(playerPos, camera) < FRESH_YARDS * FRESH_YARDS;
    const C3Vector center = atPlayer ? playerPos : camera;
    const uint32_t now = OsGetAsyncTimeMs();
    float seconds = (now - s_lastMs) * 0.001f;
    const bool fresh = !s_lastMs || seconds > FRESH_SECONDS || s_map != World::QueryMapId() || DistanceSquared(center, s_center) > FRESH_YARDS * FRESH_YARDS;
    s_lastMs = now ? now : 1;
    s_map = World::QueryMapId();
    s_center = center;

    if (fresh) {
        seconds = 0.0f;
        s_lookTimer = 0.0f;
        s_clock = 0.0f;
        s_windAngle = DayNight::GetInfo()->m_day * 2.4f;
        s_footKnown = false;
        s_lampCount = 0;
    }

    s_lookTimer -= seconds;
    // The drift is the wind times the clock, so the clock runs faster or slower, and the wind itself must stay.
    s_clock = std::fmod(s_clock + seconds * (1.0f + 0.4f * std::sin(s_clock * 0.021f) + DayNight::GetInfo()->m_weatherIntensity), CLOCK_SECONDS);

    const bool footWasKnown = s_footKnown;

    if (s_lookTimer <= 0.0f) {
        s_lookTimer = LOOK_SECONDS;
        s_indoors = CameraIndoors();
        s_moodTarget = &FindMood(AreaAt(player, center, atPlayer));

        if (!s_indoors) {
            FindFoot(center);
        }
    }

    // Nothing found yet: a little under the feet.
    const float footTarget = s_footKnown ? s_footTarget : center.z - 2.0f;
    const float heightTarget = s_footKnown ? s_heightTarget : 6.0f;

    if (fresh || !footWasKnown) {
        s_foot = footTarget;
        s_height = heightTarget;
    }

    if (fresh) {
        s_mood = *s_moodTarget;
        s_outdoors = s_indoors ? 0.0f : 1.0f;
    }

    const float footStep = 1.0f - std::exp(-seconds / FOOT_SECONDS);
    s_foot = Lerp(s_foot, footTarget, footStep);
    s_height = Lerp(s_height, heightTarget, footStep);

    const float moodStep = 1.0f - std::exp(-seconds / MOOD_SECONDS);
    float* mood = reinterpret_cast<float*>(&s_mood);
    const float* moodTarget = reinterpret_cast<const float*>(s_moodTarget);

    for (uint32_t i = 0; i < MOOD_VALUES; i++) {
        mood[i] = Lerp(mood[i], moodTarget[i], moodStep);
    }

    s_outdoors = std::clamp(s_outdoors + (s_indoors ? -seconds : seconds) / INDOOR_SECONDS, 0.0f, 1.0f);
    return seconds;
}

bool WorldFogIsOn() {
    return s_cvFog && s_cvFog->m_intValue && GxWorldFogSupported();
}

void WorldFogDraw(const C3Vector& camera) {
    if (!WorldFogIsOn()) {
        return;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    const float seconds = UpdatePlace(player, camera);

    if (s_outdoors <= 0.0f) {
        return;
    }

    const DayNight::DNInfo* info = DayNight::GetInfo();
    const float time = info->m_dayProgression * 24.0f;
    const Hour hour = HourAt(time);
    const float dawn = Smooth(4.0f, 6.0f, time) * (1.0f - Smooth(7.0f, 10.0f, time));
    const float night = std::max(Smooth(20.0f, 22.0f, time), 1.0f - Smooth(4.5f, 6.5f, time));
    const float storm = std::clamp(std::max(info->m_weatherIntensity, info->m_stormBlend), 0.0f, 1.0f);
    const float thick = s_outdoors * (1.0f + 1.2f * storm) * Lerp(1.0f, s_mood.dawn, dawn) * Lerp(1.0f, s_mood.night, night);

    GxWorldFog fog = {};
    fog.quality = static_cast<uint32_t>(std::clamp(s_cvQuality->m_intValue, 0, 2));
    fog.seconds = s_clock;

    // The game's own fog ends the view already. This adds a part to the air before it, by the zone's own distance, and
    // is no thicker for a near end than for one at 150 yards.
    const float gameEnd = std::min(info->m_fog.m_end, info->m_farClip);
    const float even = std::min(hour.even * s_mood.density * thick * 2.0f * std::clamp(s_cvDensity->m_floatValue, 0.0f, 1.0f), 1.6f);
    fog.density = even / std::clamp(gameEnd, 150.0f, 500.0f);
    fog.ground = std::min(hour.ground * s_mood.ground * thick * 2.0f * std::clamp(s_cvGround->m_floatValue, 0.0f, 1.0f), 0.04f);
    fog.foot = s_foot;
    fog.height = s_height;
    fog.patches = std::clamp((0.55f + 0.15f * std::sin(s_clock * 0.013f)) * s_mood.patches * (1.0f - 0.5f * storm), 0.0f, 1.0f);
    fog.wind[0] = 0.6f * std::cos(s_windAngle);
    fog.wind[1] = 0.6f * std::sin(s_windAngle);

    // Clear from the camera to a little behind the player.
    const float toPlayer = std::sqrt(DistanceSquared(camera, player->GetPosition()));
    fog.start = std::min(toPlayer, 40.0f) + 8.0f;
    fog.end = std::max(std::min(gameEnd, 700.0f), fog.start + 1.0f);

    // Darker than the game's fog where nothing shines, as the light comes on top.
    C3Vector color = Color(info->m_fog.m_color) * 0.75f + Color(info->m_bands.m_skyColors[4]) * 0.1f;
    fog.color = C3Vector(color.x * s_mood.tint[0], color.y * s_mood.tint[1], color.z * s_mood.tint[2]);
    fog.light = Color(info->m_light1.m_diffuse);
    fog.travel = info->m_light1.m_dir;
    fog.travel.NormalizeSafe();
    fog.beams = hour.beams * s_mood.beams * (1.0f - 0.7f * storm) * std::clamp(s_cvBeams->m_floatValue, 0.0f, 1.0f);
    fog.forward = Lerp(0.7f, 0.6f, night);

    WorldShadowRings rings;

    if (fog.beams > 0.0f && WorldShadowGetRings(rings)) {
        fog.rings = std::min(rings.count, GxWorldFog::MAX_RINGS);
        memcpy(fog.ringTex, rings.tex, sizeof(fog.ringTex));
        memcpy(fog.ringRows, rings.rows, sizeof(fog.ringRows));
    }

    // Without shadows there are no beams, only a glow all over the picture.
    if (!fog.rings) {
        fog.beams *= 0.6f;
    }

    GxWorldFogLamp lamps[GxWorldFog::MAX_LAMPS];

    if (s_cvLamps->m_intValue) {
        const float dark = std::max({ night, 0.5f * dawn, 0.5f * Smooth(18.0f, 20.0f, time), 0.4f * storm });
        fog.lampCount = GatherLamps(camera, info->m_cameraDir, seconds, Lerp(0.12f, 1.0f, dark) * s_outdoors, lamps);
        fog.lamps = lamps;
    } else {
        s_lampCount = 0;
    }

    if (fog.density <= 0.0f && fog.ground <= 0.0f) {
        return;
    }

    fog.camera = camera;
    GxWorldFogDraw(fog);
}
