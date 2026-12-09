#include "WarcraftXL/Profile.h"
#include "Movement_C.h"
#include <unordered_map>
#include "WoW/Source/Object/GameObjectDef.h"
#include "Engine/Source/Os/TimeManager.h"
#include "Engine/Source/Storm/H/storm.h"
#include "Engine/Source/Tempest/C44Matrix.h"
#include "Engine/Source/Tempest/C4Quaternion.h"
#include "WoW/Source/Object/CMovementGlobals.h"
#include "WoW/Source/Object/CMoveSpline.h"
#include "WoW/Source/Object/Movement.h"
#include "WoW/Source/Object/ObjectClient/GameObject_C.h"
#include "WoW/Source/Object/ObjectClient/Unit_C.h"
#include "WoW/Source/Object/ObjectClient/Vehicle_C.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/Ui/WorldFrame.h"
#include "WoW/Source/UIUtil/Camera.h"
#include "WoW/Source/WorldClient/World.h"

// STATIC: 0x00ADB74C
static TSExplicitList<CGGameObject_C, offsetof(CGGameObject_C, m_transportLink)> s_transports;

// VERIFY: 15b28f8e auto
// OFFSET: 0x0074B730
void MovementAddTransport(CGGameObject_C* transport) {
    s_transports.LinkToTail(transport);
}

// VERIFY: 9a06aa21 manual
// OFFSET: 0x0074B340
int32_t MovementAddToTransport(CPassenger* passenger, WOWGUID transport, int32_t reason) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return 0;
    }

    return object->AddPassenger(passenger, reason);
}

// VERIFY: b62046a6 auto
// OFFSET: 0x0074B330
CMovementGlobals* MovementGetGlobals() {
    return ClntObjMgrGetMovementGlobals();
}

// VERIFY: c58d034d auto
// OFFSET: 0x0074B320
void MovementSetGlobals(CMovementGlobals* globals) {
    ClntObjMgrSetMovementGlobals(globals);
}

// VERIFY: 49dca93b manual
// OFFSET: 0x0074B590
float MovementGetTransportFacing(WOWGUID transport) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        DebugLog("Failed to dereference transport! Provided GUID 0x%016I64X", transport);
        return 0.0f;
    }

    return object->GetFacing();
}

// VERIFY: 87477b93 manual
// OFFSET: 0x0074B430
int32_t MovementGetTransportMtxSafe(WOWGUID transport, C44Matrix* matrix) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        *matrix = object->GetMatrix();
        return 1;
    }

    matrix->d3 = 1.0f;
    matrix->c2 = 1.0f;
    matrix->b1 = 1.0f;
    matrix->a0 = 1.0f;
    matrix->d2 = 0.0f;
    matrix->d1 = 0.0f;
    matrix->d0 = 0.0f;
    matrix->c3 = 0.0f;
    matrix->c1 = 0.0f;
    matrix->c0 = 0.0f;
    matrix->b3 = 0.0f;
    matrix->b2 = 0.0f;
    matrix->b0 = 0.0f;
    matrix->a3 = 0.0f;
    matrix->a2 = 0.0f;
    matrix->a1 = 0.0f;
    return 0;
}

// VERIFY: 513fa136 auto
// OFFSET: 0x0074B4C0
int32_t MovementGetTransportMtxX(WOWGUID transport, C44Matrix* matrix, WOWGUID owner, const char* file, int32_t line) {
    if (MovementGetTransportMtxSafe(transport, matrix)) {
        return 1;
    }

    DebugLog("Failed to dereference transport! Provided GUID 0x%016I64X from %s(%d)", transport, file, line);
    return 0;
}

// VERIFY: 11a64fa7 manual
// OFFSET: 0x0074B510
void MovementGetTransportQuat(WOWGUID transport, C4Quaternion* quat) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        *quat = object->GetRotation();
        return;
    }

    DebugLog("Failed to dereference transport! Provided GUID 0x%016I64X", transport);
    quat->x = 0.0f;
    quat->y = 0.0f;
    quat->z = 0.0f;
    quat->w = 1.0f;
}

// VERIFY: 884e851b manual
// OFFSET: 0x0074B5E0
int32_t MovementInsideTransport(WOWGUID transport, const C3Vector& point) {
    CGObject_C* object = ClntObjMgrObjectPtr(transport, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return 0;
    }

    return object->IsPointInside(point);
}

// VERIFY: e4c387f6 manual
// OFFSET: 0x0074B6E0
void MovementMoveTransports(uint32_t time, uint32_t elapsed) {
#if defined(WOWDECOMP_ARCH_64)
    // Not in the original: boats, zeppelins and elevators with nobody aboard and more than 150 yards
    // from the player are moved 20 times a second instead of every frame. Where a transport is
    // depends only on the time, so it is always where it should be when it is moved.
    static int s_farEnabled = -1;
    if (s_farEnabled < 0) {
        char value[8];
        size_t got = 0;
        s_farEnabled = !(getenv_s(&got, value, sizeof(value), "WXL_FAR_UPDATES") == 0 && got > 0 && value[0] == '0');
    }

    static std::unordered_map<CGGameObject_C*, uint32_t> s_lastMoved; // transports left for later: when they last moved
    C3Vector playerPos(0.0f, 0.0f, 0.0f);
    uint64_t playerTransport = 0;
    CGUnit_C* player = s_farEnabled ? static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGUnit_C::s_activeMover, TYPE_UNIT, __FILE__, __LINE__)) : nullptr;

    if (player) {
        playerPos = player->GetPosition();
        playerTransport = player->GetTransportGUID();
    }

    std::unordered_map<CGGameObject_C*, uint32_t> kept;
#endif

    for (CGGameObject_C* transport = s_transports.Head(); transport; transport = s_transports.Next(transport)) {
#if defined(WOWDECOMP_ARCH_64)
        uint32_t since = elapsed;

        if (player) {
            const uint32_t type = transport->m_gameObject->m_typeID;
            auto found = s_lastMoved.find(transport);
            const uint32_t last = found == s_lastMoved.end() ? time - elapsed : found->second;

            if ((type == TYPE_TRANSPORT || type == TYPE_MO_TRANSPORT)
                && !static_cast<CGGameObject_C_Type_TransportBase*>(transport->m_typeData)->m_passengers.Head()
                && transport->m_obj->m_guid.m_guid != playerTransport) {
                const C3Vector at = transport->GetPosition();
                const float dx = at.x - playerPos.x;
                const float dy = at.y - playerPos.y;
                const float dz = at.z - playerPos.z;

                if (dx * dx + dy * dy + dz * dz > 150.0f * 150.0f && static_cast<int32_t>(time - last) < 50) {
#if WXL_FRAME_ENABLED
                    wxl::frame::Count("far transports left for later", 1.0);
#endif
                    kept[transport] = last;
                    continue;
                }
            }

            since = time - last;
        }
#else
        const uint32_t since = elapsed;
#endif
#if WXL_FRAME_ENABLED
        wxl::frame::Count("transports moved", 1.0);
#endif
        transport->m_typeData->UpdateMovement(time, since);
    }

#if defined(WOWDECOMP_ARCH_64)
    s_lastMoved.swap(kept); // only transports still waiting are remembered
#endif
}

// VERIFY: 1678bec4 manual
// OFFSET: 0x0074B670
void MovementNotifyTransportUnitRemoved(WOWGUID passenger, WOWGUID transport, uint8_t seat) {
    uint32_t high = (uint32_t)(transport.m_guid >> 32);

    if ((high & 0xF0F00000) == 0xF0500000 || (!(high & 0xF0000000) && ((high & 0xF07FFFFF) | (uint32_t)transport.m_guid))) {
        CGUnit_C* unit = (CGUnit_C*)ClntObjMgrObjectPtr(transport, TYPE_UNIT, __FILE__, __LINE__);

        if (unit && unit->m_vehicle) {
            unit->m_vehicle->UpdateFreeSeatMask();
        }
    }
}

// VERIFY: 06762f05 auto
// OFFSET: 0x005EEB70
void MovementNotifyZoneMgr(WOWGUID guid) {
}

// VERIFY: a22f2752 manual
// OFFSET: 0x0074B3F0
int32_t MovementObjIsTransport(WOWGUID guid) {
    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return 0;
    }

    return object->IsTransport();
}

// VERIFY: abd26a7a auto
// OFFSET: 0x0074B750
void MovementRemoveTransport(CGGameObject_C* transport) {
    s_transports.UnlinkNode(transport);
}

// VERIFY: 5adebd9b auto
// OFFSET: 0x006E8F90
int32_t MovementGetLastUpdateTime(uint32_t* time) {
    CMovementGlobals* globals = MovementGetGlobals();

    if (!globals || !(globals->m_flags & 0x1)) {
        return 0;
    }

    *time = globals->m_lastUpdateTime;

    return 1;
}

// VERIFY: a4045d99 manual
// OFFSET: 0x006F1490
int32_t MovementIdleMoveUnits(const void* data, void* param) {
    WXL_CORE_ZONE("Idle.MoveUnits"); // moving creatures, players and transports between server updates
    uint32_t now = OsGetAsyncTimeMs();
    CMovementGlobals* globals = MovementGetGlobals();
    int32_t elapsed = now - globals->m_lastUpdateTime;

    if (elapsed > 0) {
        {
        WXL_CORE_ZONE("Idle.MoveTransports"); // boats, zeppelins, elevators
        MovementMoveTransports(now, elapsed);
        }

        if (globals->m_movers.Head()) {
            WXL_CORE_ZONE("Idle.MoveCreatures"); // creatures and players walking along their paths
            CMovement_C::MoveUnits(now, globals->m_lastUpdateTime);
        }

        CGUnit_C* mover = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGUnit_C::s_activeMover, TYPE_UNIT, __FILE__, __LINE__));

        if (mover) {
            mover->UpdateFloodsafeMoveEvents(now);
        }

        globals->m_idleTime = now;
        globals->m_lastUpdateTime = now;
    }

    return 1;
}

// VERIFY: 2485f1d0 manual
// OFFSET: 0x0074B7E0
void MovementDelSpline(CMoveSpline* spline) {
    if (spline) {
        delete spline;
    }
}

// VERIFY: d283f620 auto
// OFFSET: 0x0074B380
void MovementUpdateCameraYaw(WOWGUID guid, WOWGUID transport) {
    uint32_t high = static_cast<uint32_t>(transport.m_guid >> 32);

    if ((high & 0xF0F00000) == 0xF0500000 || (!(high & 0xF0000000) && ((high & 0xF07FFFFF) | static_cast<uint32_t>(transport.m_guid)))) {
        return;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera->m_targetGUID == guid) {
        camera->MakeRelativeTo(transport);
    }
}

// VERIFY: 2098ea96 manual
// OFFSET: 0x0074B620
void MovementUpdateWorld(WOWGUID guid, const C3Vector& position, int32_t preload) {
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera->m_targetGUID == guid) {
        if (preload) {
            World::Preload(position, 1);
        } else {
            World::Update(position);
        }

        CGObject_C::UpdateAllWorldObjects();
    }
}

// VERIFY: edeb052a manual
// OFFSET: 0x0074B7B0
CMoveSpline* MovementNewSpline() {
    return new (SMemAlloc(sizeof(CMoveSpline), __FILE__, __LINE__, 0)) CMoveSpline();
}

// VERIFY: 4acb61d0 auto
// OFFSET: 0x006E9230
uint32_t MovementGetIdleTime() {
    return ClntObjMgrGetMovementGlobals()->m_idleTime;
}

// VERIFY: 0fa1ac26 auto
// OFFSET: 0x006E8F70
void MovementSetTransportUpdateTime(uint32_t time) {
    CMovementGlobals* globals = MovementGetGlobals();
    globals->m_transportTime2 = globals->m_transportTime;
    globals->m_transportTime = time;
}
