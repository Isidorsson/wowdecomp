#include "WorldEdit.h"

#if defined(WOWDECOMP_WORLD_EDIT)

#include <cmath>
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Tempest/C4Quaternion.h"
#include "WoW/Source/Object/ObjectClient/GameObject_C.h"
#include "WoW/Source/Object/ObjectClient/Unit_C.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapObj.h"
#include "WoW/Source/WorldClient/MapObjDef.h"
#include "WoW/Source/WorldClient/World.h"

namespace WorldEdit {
    MapEdits::KIND MapKind(TARGET target) {
        switch (target) {
            case TARGET_DOODAD:
                return MapEdits::KIND_DOODAD;
            case TARGET_BUILDING:
                return MapEdits::KIND_BUILDING;
            default:
                return MapEdits::KIND_NONE;
        }
    }

    // Null for elevators and ships too: they are somewhere on their way, and their spawn is the start of it.
    static CGGameObject_C* GameObject(WOWGUID guid) {
        CGGameObject_C* object = static_cast<CGGameObject_C*>(ClntObjMgrObjectPtr(guid, TYPE_GAMEOBJECT, __FILE__, __LINE__));

        if (object && (object->m_gameObject->m_typeID == TYPE_TRANSPORT || object->m_gameObject->m_typeID == TYPE_MO_TRANSPORT)) {
            return nullptr;
        }

        return object;
    }

    static CGUnit_C* Creature(WOWGUID guid) {
        return static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__));
    }

    // The building of a game object that is one, else null.
    static CMapObjDef* ObjectBuilding(const CGGameObject_C* object) {
        CMapBaseObj* base = object->m_typeData ? object->m_typeData->GetMapObjectTransportID() : nullptr;
        return base && (base->m_type & CMapBaseObj::Type_MapObjDef) ? static_cast<CMapObjDef*>(base) : nullptr;
    }

    bool TurnsFreely(const Selection& selection) {
        if (selection.m_target == TARGET_CREATURE) {
            return false;
        }

        if (selection.m_target == TARGET_GAMEOBJECT) {
            CGGameObject_C* object = GameObject(selection.m_guid);
            return object && !ObjectBuilding(object);
        }

        return true;
    }

    bool GetPlacement(const Selection& selection, MapEdits::Placement& placement) {
        placement.m_pitch = 0.0f;
        placement.m_roll = 0.0f;
        placement.m_scale = 1.0f;

        switch (selection.m_target) {
            case TARGET_GAMEOBJECT: {
                CGGameObject_C* object = GameObject(selection.m_guid);

                if (!object) {
                    return false;
                }

                placement.m_position = object->GetPosition();
                MapEdits::SetAngles(placement, C44Matrix(object->GetRotation()));
                placement.m_scale = object->GetScale();
                return true;
            }
            case TARGET_CREATURE: {
                CGUnit_C* unit = Creature(selection.m_guid);

                if (!unit) {
                    return false;
                }

                placement.m_position = unit->GetPosition();
                placement.m_yaw = unit->GetFacing();
                placement.m_scale = unit->GetScale();
                return true;
            }
            case TARGET_DOODAD:
            case TARGET_BUILDING: {
                MapEdits::Edit edit;

                if (!MapEdits::Find(MapKind(selection.m_target), selection.m_id) || !MapEdits::Describe(MapKind(selection.m_target), selection.m_id, edit)) {
                    return false;
                }

                // A drag shows the object away from where its edit has it, so the place comes from the object itself.
                C44Matrix matrix;
                CAaBox box;
                MapEdits::GetBox(MapKind(selection.m_target), selection.m_id, box, matrix);
                placement = edit.m_placement;
                placement.m_position = C3Vector(matrix.d0, matrix.d1, matrix.d2);
                MapEdits::SetAngles(placement, matrix);

                if (selection.m_target == TARGET_DOODAD) {
                    placement.m_scale = sqrtf(matrix.a0 * matrix.a0 + matrix.a1 * matrix.a1 + matrix.a2 * matrix.a2);
                }

                return true;
            }
            default:
                return false;
        }
    }

    bool SetPlacement(const Selection& selection, const MapEdits::Placement& placement) {
        switch (selection.m_target) {
            case TARGET_GAMEOBJECT: {
                CGGameObject_C* object = GameObject(selection.m_guid);

                if (!object) {
                    return false;
                }

                MapEdits::Placement unscaled = placement;
                unscaled.m_scale = 1.0f;
                C4Quaternion rotation;
                rotation.FromRotationMatrix(MapEdits::BuildMatrix(unscaled));
                object->m_passenger.m_position = placement.m_position;
                // Game objects keep their packed rotation where others keep facing and pitch.
                reinterpret_cast<C4QuaternionCompressed&>(object->m_passenger.m_facing) = rotation;
                object->UpdateWorldObject(0);
                CMapObjDef* building = ObjectBuilding(object);

                if (building) {
                    World::ObjectUpdate(static_cast<CMapBaseObj*>(building), &placement.m_position, placement.m_yaw, 0.0f, 0.0f, 0);
                }

                return true;
            }
            case TARGET_CREATURE: {
                CGUnit_C* unit = Creature(selection.m_guid);

                if (!unit) {
                    return false;
                }

                unit->m_movement->m_position = placement.m_position;
                unit->m_movement->m_facing = placement.m_yaw;
                unit->UpdateWorldObject(0);
                return true;
            }
            case TARGET_DOODAD:
            case TARGET_BUILDING:
                return MapEdits::Preview(MapKind(selection.m_target), selection.m_id, placement);
            default:
                return false;
        }
    }

    bool GetBox(const Selection& selection, CAaBox& box, C44Matrix& matrix) {
        if (MapKind(selection.m_target) != MapEdits::KIND_NONE) {
            return MapEdits::GetBox(MapKind(selection.m_target), selection.m_id, box, matrix);
        }

        CGObject_C* object = nullptr;

        if (selection.m_target == TARGET_GAMEOBJECT) {
            CGGameObject_C* gameObject = GameObject(selection.m_guid);
            CMapObjDef* building = gameObject ? ObjectBuilding(gameObject) : nullptr;

            if (building && building->m_owner && building->m_owner->m_isGroupLoaded) {
                building->m_owner->GetBounds(&box);
                matrix = building->m_mat;
                return true;
            }

            object = gameObject;
        } else if (selection.m_target == TARGET_CREATURE) {
            object = Creature(selection.m_guid);
        }

        MapEdits::Placement placement;

        if (!object || !GetPlacement(selection, placement)) {
            return false;
        }

        matrix = MapEdits::BuildMatrix(placement);
        CM2Model* model = object->GetObjectModel();
        box.b = C3Vector(-0.5f, -0.5f, 0.0f);
        box.t = C3Vector(0.5f, 0.5f, 1.0f);

        if (model && model->IsLoaded(0, 0)) {
            box = model->GetBoundingBox();
        }

        return true;
    }

    static void AddToHitTest(CM2Model* model, void* owner) {
        if (!(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
            return;
        }

        if (!model->m_hitTestPrev) {
            CM2Model** head = &model->m_scene->m_hitTestList;
            model->m_hitTestPrev = head;
            model->m_hitTestNext = *head;
            *head = model;

            if (model->m_hitTestNext) {
                model->m_hitTestNext->m_hitTestPrev = &model->m_hitTestNext;
            }
        }

        model->m_hitTestMode = CM2Model::HIT_TEST_RENDER;
        model->m_hitTestGroup = 0;
        model->m_hitTestOwner = owner;
    }

    // Players, pets and what rides on a ship are not the map's to edit.
    static int32_t AddVisibleObject(WOWGUID guid, void*) {
        CGObject_C* object = nullptr;

        if (guid.IsGameObject()) {
            CGGameObject_C* gameObject = GameObject(guid);

            if (gameObject && !gameObject->m_passenger.m_transportGuid && !ObjectBuilding(gameObject)) {
                object = gameObject;
            }
        } else if (guid.IsCreature() || guid.IsVehicle()) {
            CGUnit_C* unit = Creature(guid);

            if (unit && !unit->GetTransportGUID()) {
                object = unit;
            }
        }

        CM2Model* model = object ? object->GetObjectModel() : nullptr;

        if (model) {
            AddToHitTest(model, object);
        }

        return 1;
    }

    struct BuildingSearch {
        CMapObjDef* m_building;
        WOWGUID m_guid;
    };

    static int32_t MatchBuilding(WOWGUID guid, void* param) {
        BuildingSearch* search = static_cast<BuildingSearch*>(param);

        if (!guid.IsGameObject()) {
            return 1;
        }

        CGGameObject_C* object = GameObject(guid);

        if (object && ObjectBuilding(object) == search->m_building) {
            search->m_guid = guid;
            return 0;
        }

        return 1;
    }

    Selection Pick(const Ray& ray, const C3Vector& camera) {
        Selection selection = { TARGET_NONE, WOWGUID(), 0 };
        CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[GxXform_View];
        C44Matrix view = stack.m_mtx[stack.m_level];
        C3Vector end = ray.m_start + ray.m_direction * ray.m_length;
        C3Vector viewStart = (ray.m_start - camera) * view;
        C3Vector viewEnd = (end - camera) * view;
        float distance = 1.0f;

        World::s_m2Scene->BeginHitTest();
        ClntObjMgrEnumVisibleObjects(AddVisibleObject, nullptr);
        CGObject_C* object = static_cast<CGObject_C*>(World::s_m2Scene->EndHitTest(viewStart, viewEnd, distance, 0));

        if (object) {
            selection.m_guid = object->m_obj->m_guid;
            selection.m_target = selection.m_guid.IsGameObject() ? TARGET_GAMEOBJECT : TARGET_CREATURE;
        } else {
            distance = 1.0f;
        }

        // Ground in front hides what is behind it.
        C3Vector ground;

        if (World::Intersect(ray.m_start, end, &ground, &distance, WORLD_QUERY_TERRAIN, nullptr)) {
            selection = { TARGET_NONE, WOWGUID(), 0 };
        }

        MapEdits::KIND kind;
        uint32_t id;

        if (MapEdits::Pick(ray.m_start, end, viewStart, viewEnd, distance, kind, id)) {
            selection.m_target = kind == MapEdits::KIND_DOODAD ? TARGET_DOODAD : TARGET_BUILDING;
            selection.m_guid = WOWGUID();
            selection.m_id = id;
        }

        BuildingSearch search = { MapEdits::PickBuilding(ray.m_start, end, distance), WOWGUID() };

        if (search.m_building) {
            ClntObjMgrEnumVisibleObjects(MatchBuilding, &search);
            selection = { search.m_guid ? TARGET_GAMEOBJECT : TARGET_NONE, search.m_guid, 0 };
        }

        return selection;
    }

    bool IntersectGround(const Ray& ray, const Selection* ignored, C3Vector& point) {
        CMapBaseObj* object = nullptr;

        if (ignored && ignored->m_target == TARGET_BUILDING) {
            object = MapEdits::Find(MapEdits::KIND_BUILDING, ignored->m_id);
        } else if (ignored && ignored->m_target == TARGET_GAMEOBJECT) {
            CGGameObject_C* gameObject = GameObject(ignored->m_guid);
            object = gameObject ? ObjectBuilding(gameObject) : nullptr;
        }

        uint32_t flag = object ? object->m_flags & MAPOBJ_FLAG_NO_HITTEST : 0;

        if (object) {
            object->m_flags = static_cast<MapObjFlag>(object->m_flags | MAPOBJ_FLAG_NO_HITTEST);
        }

        float distance = 1.0f;
        C3Vector end = ray.m_start + ray.m_direction * ray.m_length;
        int32_t hit = World::Intersect(ray.m_start, end, &point, &distance, WORLD_QUERY_TERRAIN | WORLD_QUERY_WMO_COLLISION, nullptr);

        if (object) {
            object->m_flags = static_cast<MapObjFlag>((object->m_flags & ~MAPOBJ_FLAG_NO_HITTEST) | flag);
        }

        return hit != 0;
    }
}

#endif
