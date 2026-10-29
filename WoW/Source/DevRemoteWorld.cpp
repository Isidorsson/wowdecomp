#include "DevRemoteWorld.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "Engine/Source/Tempest/C3Vector.h"
#include "WoW/Source/DevRemoteJson.h"
#include "WoW/Source/Object/ObjectClient/GameObject_C.h"
#include "WoW/Source/Object/ObjectClient/Player_C.h"
#include "WoW/Source/Object/ObjectClient/Unit_C.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/Ui/GameUI.h"

static const size_t OBJECTS_LIMIT = 200;

static const char* TypeName(OBJECT_TYPE_ID type) {
    switch (type) {
        case ID_UNIT: return "unit";
        case ID_PLAYER: return "player";
        case ID_GAMEOBJECT: return "gameobject";
        case ID_DYNAMICOBJECT: return "dynamicobject";
        case ID_CORPSE: return "corpse";
        default: return nullptr;
    }
}

// "guid", "type", "entry", "name" and the position, shared by state and objects. Ends without a comma.
static void AppendIdentity(std::string& out, CGObject_C* object) {
    C3Vector position = object->GetPosition();
    const char* type = TypeName(object->m_typeId);
    char buffer[256];
    snprintf(buffer, sizeof(buffer), "\"guid\":\"0x%016llX\",\"type\":\"%s\",\"entry\":%u,\"x\":%.3f,\"y\":%.3f,\"z\":%.3f,\"facing\":%.3f,\"name\":",
        static_cast<unsigned long long>(object->m_obj->m_guid.m_guid), type ? type : "other", object->m_obj->m_entryID,
        position.x, position.y, position.z, object->GetFacing());
    out += buffer;
    DevRemoteJsonString(out, object->GetObjectName());
}

std::string DevRemoteDescribeUnit(const std::string& which) {
    CGUnit_C* unit = nullptr;

    if (which.empty() || which == "player") {
        unit = ClntObjMgrGetActivePlayerObj();
    } else if (which == "target") {
        unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGGameUI::m_lockedTarget, TYPE_UNIT, __FILE__, __LINE__));
    } else {
        return "error: state takes 'player' or 'target'\n";
    }

    if (!unit) {
        return "error: no " + (which.empty() ? std::string("player") : which) + "\n";
    }

    std::string out = "{";
    AppendIdentity(out, unit);

    char buffer[512];
    snprintf(buffer, sizeof(buffer),
        ",\"mapId\":%u,\"standState\":%u,\"clientStandState\":%u,\"animStandState\":%u,\"baseAnim\":%u,\"torsoAnim\":%u,\"pendingAnim\":%d,\"awaitingEndAnim\":%d,\"moveFlags\":\"0x%08X\",\"animFlags\":\"0x%08X\",\"castSpellId\":%u}\n",
        ClntObjMgrGetMapID(),
        unit->m_unit->m_unitFieldBytes1[0],
        static_cast<uint32_t>(unit->GetClientStandState()),
        static_cast<uint32_t>(unit->m_animStandState),
        unit->GetCurrentBaseAnimId(),
        unit->GetCurrentTorsoAnimId(),
        unit->m_pendingAnimId,
        unit->m_awaitingEndAnimId,
        unit->m_movement->m_flags,
        unit->m_animFlags,
        unit->m_castSpellId);

    return out + buffer;
}

static int32_t CollectGuid(WOWGUID guid, void* param) {
    static_cast<std::vector<WOWGUID>*>(param)->push_back(guid);
    return 1;
}

static void AppendDetails(std::string& out, CGObject_C* object) {
    char buffer[160];

    if (object->m_typeId == ID_UNIT || object->m_typeId == ID_PLAYER) {
        CGUnitData* data = static_cast<CGUnit_C*>(object)->m_unit;
        snprintf(buffer, sizeof(buffer), ",\"displayId\":%u,\"level\":%u,\"health\":%d,\"maxHealth\":%u",
            data->m_unitFieldDisplayid, data->m_unitFieldLevel, data->m_unitFieldHealth, data->m_unitFieldMaxhealth);
        out += buffer;
    } else if (object->m_typeId == ID_GAMEOBJECT) {
        CGGameObjectData* data = static_cast<CGGameObject_C*>(object)->m_gameObject;
        snprintf(buffer, sizeof(buffer), ",\"displayId\":%u,\"goType\":%d,\"goState\":%d", data->m_displayID, data->m_typeID, data->m_state);
        out += buffer;
    }
}

struct NearObject {
    CGObject_C* object;
    float distance;
};

static bool TypeListed(const std::string& types, const char* type) {
    if (types.empty() || types == "*") {
        return true;
    }

    std::string padded = "," + types + ",";
    return padded.find("," + std::string(type) + ",") != std::string::npos;
}

static std::vector<NearObject> FindNear(CGPlayer_C* player, float radius, const std::string& types) {
    std::vector<WOWGUID> guids;
    ClntObjMgrEnumVisibleObjects(CollectGuid, &guids);

    C3Vector origin = player->GetPosition();
    std::vector<NearObject> nearby;

    for (const WOWGUID& guid : guids) {
        CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);
        const char* type = object ? TypeName(object->m_typeId) : nullptr;

        if (!type || object == player || !TypeListed(types, type)) {
            continue;
        }

        float distance = C3Vector::Distance(origin, object->GetPosition());

        if (distance <= radius) {
            nearby.push_back({ object, distance });
        }
    }

    std::sort(nearby.begin(), nearby.end(), [](const NearObject& a, const NearObject& b) { return a.distance < b.distance; });
    return nearby;
}

std::string DevRemoteListObjects(float radius, const std::string& types) {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return "error: not in the world\n";
    }

    std::vector<NearObject> nearby = FindNear(player, radius, types);
    std::string out = "[";

    for (size_t i = 0; i < nearby.size() && i < OBJECTS_LIMIT; i++) {
        char distance[32];
        snprintf(distance, sizeof(distance), ",\"dist\":%.2f", nearby[i].distance);
        out += i ? ",{" : "{";
        AppendIdentity(out, nearby[i].object);
        out += distance;
        AppendDetails(out, nearby[i].object);
        out += '}';
    }

    return out + "]\n";
}

#else

std::string DevRemoteDescribeUnit(const std::string& which) {
    return "";
}

std::string DevRemoteListObjects(float radius, const std::string& types) {
    return "";
}

#endif
