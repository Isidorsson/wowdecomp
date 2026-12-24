#include "WoW/Source/Ui/WorldFrame_Fog.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/Types.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Model2/M2Data.h"
#include "Engine/Source/Model2/M2Light.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Model2/M2Shared.h"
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
#include "WoW/Source/WorldClient/MapDoodadDef.h"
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
// The mist is thin, for the view's sake: with its true share of the sun, shafts of light between trees would not show.
static const float BEAM_BOOST = 6.5f;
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
// Buildings' own lights leave the rest to models: a city has hundreds, nearly all of them in rooms.
static const uint32_t MAX_BUILDING_LIGHTS = 128;
// How many new lamps a frame are tested for a roof.
static const uint32_t MAX_ROOF_TESTS = 4;
// The number of a model's light and that of a lamp model without one; a building's lights have their place in its list.
static const uint32_t MODEL_LIGHT = 0xFFFFFFFF;
static const uint32_t LAMP_MODEL = 0xFFFFFFFE;
// The number of the first lamp in a building's mesh.
static const uint32_t MESH_LAMP = 0x80000000;
// A lamp without a colour of its own.
static const C3Vector WARM_LAMP(1.0f, 0.68f, 0.34f);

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
        } else if (index < LAMP_MODEL && known.index >= (index < MESH_LAMP ? MESH_LAMP : LAMP_MODEL) && DistanceSquared(known.at, at) < 6.0f) {
            // A building often has a light of its own where one of its lamps stands.
            return;
        } else if (index == LAMP_MODEL && (known.index == MODEL_LIGHT || (known.index == LAMP_MODEL && known.owner < owner)) && DistanceSquared(known.at, at) < 1.0f) {
            // A flame in a brazier, or candles side by side.
            return;
        }
    }

    // A jump: another model in the same memory.
    if (lamp && DistanceSquared(lamp->at, at) > 100.0f) {
        *lamp = {};
    } else if (!lamp) {
        if (s_lampCount == MAX_KNOWN_LAMPS || (index < MESH_LAMP && s_lampCount >= MAX_BUILDING_LIGHTS)) {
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

// Most lamp models have no light, only a picture of one: a glow card, or particles.
struct Bulb {
    uint32_t name; // the hash of the model's file name
    bool known;
    bool lit;
    C3Vector at; // in the model's space
    C3Vector color;
    float reach;
};

struct PlacedLamp {
    const void* owner; // only to know it again
    C3Vector at;
    C3Vector color;
    float reach;
    uint32_t pass;
};

static const uint32_t MAX_BULBS = 1024;
static const uint32_t MAX_PLACED_LAMPS = 256;
// In how many frames all placed models are looked through once.
static const uint32_t PASS_FRAMES = 32;
static Bulb s_bulbs[MAX_BULBS];
static PlacedLamp s_placed[MAX_PLACED_LAMPS];
static uint32_t s_placedCount;
static uint32_t s_placedSlot;
static uint32_t s_placedPass;

// Whether the last part of a path holds one of the words, which are in small letters.
template <uint32_t N>
static bool NameHas(const char* path, const char* const (&words)[N]) {
    char name[128];
    uint32_t length = 0;

    for (const char* c = path; *c; c++) {
        if (*c == '\\' || *c == '/') {
            length = 0;
        } else if (length < sizeof(name) - 1) {
            name[length++] = *c >= 'A' && *c <= 'Z' ? *c + ('a' - 'A') : *c;
        }
    }

    name[length] = '\0';

    for (const char* word : words) {
        if (strstr(name, word)) {
            return true;
        }
    }

    return false;
}

static bool IsLampName(const char* path) {
    static const char* const lamps[] = { "lamp", "lantern", "torch", "brazier", "sconce", "candle", "chandelier", "bonfire", "campfire", "lightpost", "streetlight", "hanginglight", "standinglight", "lightpole" };
    static const char* const unlit[] = { "off", "_out", "unlit", "nolight", "extinguish", "cold", "broken", "busted", "ruined", "wreck", "destroyed", "fallen", "smoke", "clamp" };
    return NameHas(path, lamps) && !NameHas(path, unlit);
}

static bool IsGlowName(const char* path) {
    static const char* const glows[] = { "glow", "flare", "halo", "flame", "fire", "candle", "lens" };
    return NameHas(path, glows);
}

static const char* TextureName(const M2Data& data, uint32_t index) {
    return index < data.m_textures.m_count && data.m_textures[index].m_filename.m_count > 1 ? data.m_textures[index].m_filename.Data() : "";
}

// A lamp's colour from its glow's, made as bright as a torch in a hand. A glow without a colour of its own has it in
// its picture, of which only the name is known here.
static C3Vector BulbColor(C3Vector color, const char* texture) {
    static const char* const blue[] = { "blue", "blugr" };
    static const char* const green[] = { "green" };
    static const char* const purple[] = { "purple", "violet" };
    color = C3Vector(std::clamp(color.x, 0.0f, 1.0f), std::clamp(color.y, 0.0f, 1.0f), std::clamp(color.z, 0.0f, 1.0f));
    const float most = std::max({ color.x, color.y, color.z });

    if (most < 0.05f || std::min({ color.x, color.y, color.z }) > 0.8f * most) {
        if (NameHas(texture, blue)) {
            return C3Vector(0.45f, 0.7f, 1.0f);
        }

        if (NameHas(texture, green)) {
            return C3Vector(0.5f, 1.0f, 0.45f);
        }

        if (NameHas(texture, purple)) {
            return C3Vector(0.75f, 0.45f, 1.0f);
        }

        return WARM_LAMP;
    }

    // The light is paler than the card, whose colour is laid over a coloured picture.
    return color * (0.8f / most) + C3Vector(0.2f, 0.2f, 0.2f);
}

// Where a model's glow is, and its colour. False without one, and for a model with a light of its own.
static bool FindBulb(const CM2Shared& shared, Bulb& bulb) {
    const M2Data& data = *shared.m_data;
    const M2SkinProfile& skin = *shared.m_skinData;

    for (uint32_t i = 0; i < data.m_lights.m_count; i++) {
        if (data.m_lights[i].m_type == M2LIGHT_POINT) {
            return false;
        }
    }

    const CAaBox& box = data.m_bounds.m_extent;
    const auto inside = [&box](const C3Vector& at) {
        return at.x > box.b.x - 1.0f && at.y > box.b.y - 1.0f && at.z > box.b.z - 1.0f && at.x < box.t.x + 1.0f && at.y < box.t.y + 1.0f && at.z < box.t.z + 1.0f;
    };

    C3Vector sum(0.0f, 0.0f, 0.0f);
    C3Vector color(0.0f, 0.0f, 0.0f);
    const char* texture = "";
    uint32_t found = 0;
    uint32_t best = 0;

    // Cards that are named a glow and turn to the camera are the surest; of several alike, as on a chandelier, the middle.
    for (uint32_t i = 0; i < skin.m_batches.m_count; i++) {
        const M2Batch& batch = skin.m_batches[i];

        if (batch.m_materialIndex >= data.m_materials.m_count || batch.m_skinSectionIndex >= skin.m_skinSections.m_count) {
            continue;
        }

        const M2BLEND blend = data.m_materials[batch.m_materialIndex].m_blendMode;
        const bool adds = blend == M2BLEND_NO_ALPHA_ADD || blend == M2BLEND_ADD;

        if (!adds && blend != M2BLEND_ALPHA) {
            continue;
        }

        const M2SkinSection& section = skin.m_skinSections[batch.m_skinSectionIndex];
        const char* name = batch.m_textureComboIndex < data.m_textureCombos.m_count ? TextureName(data, data.m_textureCombos[batch.m_textureComboIndex]) : "";
        C3Vector at = section.m_centerPosition;
        bool turns = section.m_boneCount > 0;

        for (uint32_t j = 0; j < section.m_boneCount && turns; j++) {
            const uint32_t combo = section.m_boneComboIndex + j;
            const uint32_t bone = combo < data.m_boneCombos.m_count ? data.m_boneCombos[combo] : 0xFFFFFFFF;
            turns = bone < data.m_bones.m_count && (data.m_bones[bone].m_flags & M2CompBone::FLAGS::BILLBOARD_MASK);

            // The bulb, unless the card was drawn away from it.
            if (turns && j == 0 && DistanceSquared(data.m_bones[bone].m_pivot, section.m_centerPosition) < 1.0f) {
                at = data.m_bones[bone].m_pivot;
            }
        }

        const uint32_t rank = (turns ? 1 : 0) + (IsGlowName(name) ? 1 : 0);

        if (rank < (adds ? 1u : 2u) || rank < best || !inside(at)) {
            continue;
        }

        if (rank > best) {
            best = rank;
            found = 0;
            sum = C3Vector(0.0f, 0.0f, 0.0f);
        }

        sum = sum + at;

        if (found++) {
            continue;
        }

        texture = name;
        color = C3Vector(0.0f, 0.0f, 0.0f);

        if (batch.m_colorIndex < data.m_colors.m_count) {
            // The keys of a sequence in a file of its own may not be there.
            const M2Track<C3Vector>& track = data.m_colors[batch.m_colorIndex].m_color;
            const bool loaded = track.m_loopIndex != 0xFFFF || (data.m_sequences.m_count && (data.m_sequences[0].m_flags & M2Sequence::FLAGS::LOADED));

            if (loaded && track.m_sequenceKeys.m_count && track.m_sequenceKeys[0].m_count) {
                color = track.m_sequenceKeys[0][0];
            }
        }
    }

    for (uint32_t i = 0; !best && i < data.m_particles.m_count; i++) {
        const M2Particle& particle = data.m_particles[i];
        const char* name = TextureName(data, particle.m_textureIndex);
        const bool adds = particle.m_blendMode == M2PARTICLEBLEND_NO_ALPHA_ADD || particle.m_blendMode == M2PARTICLEBLEND_ADD;

        if ((!adds && (particle.m_blendMode != M2PARTICLEBLEND_ALPHA || !IsGlowName(name))) || !inside(particle.m_position)) {
            continue;
        }

        sum = sum + particle.m_position;

        if (!found++) {
            const M2Array<C3Vector>& colors = particle.m_colorTrack.m_values;
            texture = name;
            color = colors.m_count ? colors[colors.m_count / 2] * (1.0f / 255.0f) : C3Vector(0.0f, 0.0f, 0.0f);
        }
    }

    // A small lantern may shine by its picture alone.
    static const char* const lantern[] = { "lantern" };

    if (!found && box.t.z - box.b.z < 2.2f && NameHas(shared.m_fileName, lantern)) {
        sum = (box.b + box.t) * 0.5f;
        found = 1;
    }

    if (!found) {
        return false;
    }

    static const char* const candle[] = { "candle" };
    const float bright = NameHas(shared.m_fileName, candle) ? 0.5f : 1.0f;
    bulb.at = sum * (1.0f / found);
    bulb.color = BulbColor(color, texture) * bright;
    bulb.reach = 4.0f + 6.0f * bright;
    return true;
}

// What is known of a model's file; nullptr as long as it is not loaded.
static const Bulb* BulbOf(const CM2Shared& shared) {
    Bulb& bulb = s_bulbs[shared.m_fileNameHash % MAX_BULBS];

    if (bulb.known && bulb.name == shared.m_fileNameHash) {
        return &bulb;
    }

    const bool lamp = IsLampName(shared.m_fileName);
    const uint32_t loaded = CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED | CM2Shared::SHARED_FLAGS::FLAG_SKIN_LOADED;

    if (lamp && ((shared.m_flags & loaded) != loaded || !shared.m_data || !shared.m_skinData)) {
        return nullptr;
    }

    bulb.name = shared.m_fileNameHash;
    bulb.lit = lamp && FindBulb(shared, bulb);
    bulb.known = true;
    return &bulb;
}

static void PlaceLamp(const CMapDoodadDef* doodad, const Bulb& bulb) {
    PlacedLamp* lamp = nullptr;

    for (uint32_t i = 0; i < s_placedCount && !lamp; i++) {
        if (s_placed[i].owner == doodad) {
            lamp = &s_placed[i];
        }
    }

    if (!lamp) {
        if (s_placedCount == MAX_PLACED_LAMPS) {
            return;
        }

        lamp = &s_placed[s_placedCount++];
    }

    *lamp = { doodad, bulb.at * doodad->m_mat, bulb.color, bulb.reach, s_placedPass };
}

// The lamp models of the ground and of buildings' outsides. They do not move, so a part of them is looked at each frame
// and what was found is kept, without the models themselves: these may be gone by the next frame.
static void SeeLampModels(const C3Vector& camera) {
    auto& slots = CMap::doodadDefHash.m_slotlistarray;
    const float within = LAMP_YARDS + 20.0f;

    for (uint32_t left = slots.m_count / PASS_FRAMES + 1; left && s_placedSlot < slots.m_count; left--) {
        auto& slot = slots.m_data[s_placedSlot++];

        for (CMapDoodadDef* doodad = slot.Head(); doodad; doodad = slot.Next(doodad)) {
            if ((doodad->m_flags & (MAPOBJ_FLAG_INTERIOR | MAPOBJ_FLAG_DISABLED)) || !doodad->m_model || !doodad->m_model->m_shared || DistanceSquared(doodad->m_position, camera) > within * within) {
                continue;
            }

            const Bulb* bulb = BulbOf(*doodad->m_model->m_shared);

            if (bulb && bulb->lit) {
                PlaceLamp(doodad, *bulb);
            }
        }
    }

    if (s_placedSlot >= slots.m_count) {
        for (uint32_t i = 0; i < s_placedCount;) {
            if (s_placed[i].pass != s_placedPass) {
                s_placed[i] = s_placed[--s_placedCount];
            } else {
                i++;
            }
        }

        s_placedSlot = 0;
        s_placedPass++;
    }

    for (uint32_t i = 0; i < s_placedCount; i++) {
        const PlacedLamp& lamp = s_placed[i];

        if (DistanceSquared(lamp.at, camera) <= LAMP_YARDS * LAMP_YARDS) {
            SeeLamp(lamp.owner, LAMP_MODEL, lamp.at, lamp.color, lamp.reach);
        }
    }
}

// The lamps in the mesh of a building's file, in the building's space. Nothing of the file itself is kept.
struct MeshFile {
    uint32_t name; // the hash of the file's name
    uint32_t usedMs;
    bool glass[256]; // the materials that are lamp glass
    bool any;
    uint32_t next; // the group to look at next
    uint32_t left; // how many are not looked through yet
    std::vector<bool> done;
    std::vector<C3Vector> lamps;
};

static const uint32_t MESH_KEEP_MS = 60000;
// How many groups of a building are asked for each frame. Only one a frame has its triangles read.
static const uint32_t MESH_GROUPS = 32;
static const uint32_t MAX_GROUP_LAMPS = 128;
static std::vector<MeshFile> s_meshFiles;

static MeshFile& MeshFileOf(const CMapObj& building, uint32_t now) {
    for (MeshFile& file : s_meshFiles) {
        if (file.name == building.m_hashval && file.done.size() == static_cast<uint32_t>(building.m_groupInfoCount)) {
            file.usedMs = now;
            return file;
        }
    }

    MeshFile file = {};
    file.name = building.m_hashval;
    file.usedMs = now;
    file.left = building.m_groupInfoCount;
    file.done.resize(file.left);

    for (int32_t i = 0; building.m_materialList && i < std::min(building.m_materialsCount, 256); i++) {
        static const char* const glass[] = { "lampglass" };
        const uint32_t name = building.m_materialList[i].m_texture1;
        file.glass[i] = name < static_cast<uint32_t>(building.m_texturesSize) && NameHas(&building.m_textureNameList[name], glass);
        file.any = file.any || file.glass[i];
    }

    s_meshFiles.push_back(std::move(file));
    return s_meshFiles.back();
}

// Adds a group's lamps: the panes of glass that lie together are one. False if it has no glass.
static bool FindMeshLamps(const CMapObjGroup& group, MeshFile& file) {
    static const float JOIN_YARDS = 0.5f;
    CAaBox lamps[MAX_GROUP_LAMPS];
    uint32_t count = 0;
    bool found = false;

    for (int32_t i = 0; group.m_batchList && group.m_indices && group.m_vertexList && i < group.m_batchListCount; i++) {
        const SMOBatch& batch = group.m_batchList[i];

        if (!file.glass[batch.m_texture] || batch.m_indexStart + batch.m_indexCount > static_cast<uint32_t>(group.m_indicesCount)) {
            continue;
        }

        found = true;

        for (uint32_t j = 0; j + 2 < batch.m_indexCount; j += 3) {
            const uint16_t* corner = &group.m_indices[batch.m_indexStart + j];

            if (std::max({ corner[0], corner[1], corner[2] }) >= group.m_vertexListCount) {
                continue;
            }

            const C3Vector& a = group.m_vertexList[corner[0]];
            const C3Vector& b = group.m_vertexList[corner[1]];
            const C3Vector& c = group.m_vertexList[corner[2]];
            CAaBox box;
            box.b = C3Vector(std::min({ a.x, b.x, c.x }), std::min({ a.y, b.y, c.y }), std::min({ a.z, b.z, c.z }));
            box.t = C3Vector(std::max({ a.x, b.x, c.x }), std::max({ a.y, b.y, c.y }), std::max({ a.z, b.z, c.z }));

            // It can close the gap between several.
            for (uint32_t k = 0; k < count;) {
                const CAaBox& lamp = lamps[k];

                if (box.b.x > lamp.t.x + JOIN_YARDS || box.b.y > lamp.t.y + JOIN_YARDS || box.b.z > lamp.t.z + JOIN_YARDS || box.t.x < lamp.b.x - JOIN_YARDS || box.t.y < lamp.b.y - JOIN_YARDS || box.t.z < lamp.b.z - JOIN_YARDS) {
                    k++;
                    continue;
                }

                box.b = C3Vector(std::min(box.b.x, lamp.b.x), std::min(box.b.y, lamp.b.y), std::min(box.b.z, lamp.b.z));
                box.t = C3Vector(std::max(box.t.x, lamp.t.x), std::max(box.t.y, lamp.t.y), std::max(box.t.z, lamp.t.z));
                lamps[k] = lamps[--count];
                k = 0;
            }

            if (count < MAX_GROUP_LAMPS) {
                lamps[count++] = box;
            }
        }
    }

    for (uint32_t i = 0; i < count; i++) {
        const C3Vector size = lamps[i].t - lamps[i].b;
        const float largest = std::max({ size.x, size.y, size.z });

        // A splinter is no lamp, and a large pane is a window.
        if (largest > 0.15f && largest < 2.0f) {
            file.lamps.push_back((lamps[i].b + lamps[i].t) * 0.5f);
        }
    }

    return found;
}

// The street lamps that are part of a building's mesh, as a city's: known by the name of their glass.
static void SeeMeshLamps(const C3Vector& camera) {
    const uint32_t now = OsGetAsyncTimeMs();
    bool read = false;

    for (CMapObjDef* def = CMap::mapObjDefHash.m_fulllist.Head(); def; def = CMap::mapObjDefHash.m_fulllist.Next(def)) {
        CMapObj* owner = def->m_owner;

        if ((def->m_flags & (MAPOBJ_FLAG_DISABLED | MAPOBJ_FLAG_NO_HITTEST)) || !owner || !owner->m_isGroupLoaded || owner->m_groupInfoCount <= 0) {
            continue;
        }

        const float within = LAMP_YARDS + def->m_sphere.r;

        if (DistanceSquared(def->m_sphere.c, camera) > within * within) {
            continue;
        }

        MeshFile& file = MeshFileOf(*owner, now);

        if (!file.any) {
            continue;
        }

        const uint32_t groups = static_cast<uint32_t>(file.done.size());

        for (uint32_t i = 0; i < std::min(MESH_GROUPS, groups) && file.left && !read; i++) {
            const uint32_t index = file.next;
            file.next = (index + 1) % groups;
            const CMapObjGroup* group = file.done[index] ? nullptr : owner->GetGroup(index, 0);

            if (group) {
                read = (group->m_flags & CMapObjGroup::MOGP_FLAGS::F_EXTERIOR_CLASSIFICATION_MASK) && FindMeshLamps(*group, file);
                file.done[index] = true;
                file.left--;
            }
        }

        for (uint32_t i = 0; i < file.lamps.size(); i++) {
            const C3Vector at = file.lamps[i] * def->m_mat;

            if (DistanceSquared(at, camera) <= LAMP_YARDS * LAMP_YARDS) {
                SeeLamp(def, MESH_LAMP + i, at, WARM_LAMP, 10.0f);
            }
        }
    }

    s_meshFiles.erase(std::remove_if(s_meshFiles.begin(), s_meshFiles.end(), [now](const MeshFile& file) { return now - file.usedMs > MESH_KEEP_MS; }), s_meshFiles.end());
}

static void ForgetLamps() {
    s_meshFiles.clear();
    s_lampCount = 0;
    s_placedCount = 0;
    s_placedSlot = 0;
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

// The glow is the fog's thickness times the light, and thin fog would hardly show it: there the lamps are stronger.
// The most is LAMP_BOOST, so that a lamp still glows less the thinner the fog is.
static const float LAMP_FOG = 0.008f;
static const float LAMP_BOOST = 3.5f;

static float LampBoost(const GxWorldFog& fog, const C3Vector& at) {
    const float thick = fog.density + fog.ground * std::exp(-std::max(at.z - fog.foot, 0.0f) / std::max(fog.height, 0.1f));
    return thick < LAMP_FOG ? std::min(std::pow(LAMP_FOG / std::max(thick, 1.0e-6f), 0.7f), LAMP_BOOST) : 1.0f;
}

static uint32_t GatherLamps(const GxWorldFog& fog, const C3Vector& camera, const C3Vector& look, float seconds, float dark, GxWorldFogLamp (&out)[GxWorldFog::MAX_LAMPS]) {
    const float strength = Lerp(0.12f, 1.0f, dark) * s_outdoors;

    for (uint32_t i = 0; i < s_lampCount; i++) {
        s_lamps[i].seen = false;
    }

    SeeModelLights(camera);
    SeeLampModels(camera);
    SeeMeshLamps(camera);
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
            out[shown].color = lamp.color * (scale * Lerp(1.0f, LampBoost(fog, lamp.at), dark));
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
        ForgetLamps();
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

    // Clear from the camera to a little behind the player, in the dark only to the player: a lamp shows its glow no nearer
    // than this.
    const float evening = std::max({ night, 0.5f * dawn, 0.5f * Smooth(18.0f, 20.0f, time) });
    const float toPlayer = std::sqrt(DistanceSquared(camera, player->GetPosition()));
    fog.start = std::min(toPlayer, 40.0f) + Lerp(8.0f, 1.0f, evening);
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

        if (fog.rings) {
            fog.beams *= BEAM_BOOST;
        }
    }

    // Without shadows there are no beams, only a glow all over the picture.
    if (!fog.rings) {
        fog.beams *= 0.6f;
    }

    GxWorldFogLamp lamps[GxWorldFog::MAX_LAMPS];

    if (s_cvLamps->m_intValue) {
        fog.lampCount = GatherLamps(fog, camera, info->m_cameraDir, seconds, std::max(evening, 0.4f * storm), lamps);
        fog.lamps = lamps;
    } else {
        ForgetLamps();
    }

    if (fog.density <= 0.0f && fog.ground <= 0.0f) {
        return;
    }

    fog.camera = camera;
    GxWorldFogDraw(fog);
}
