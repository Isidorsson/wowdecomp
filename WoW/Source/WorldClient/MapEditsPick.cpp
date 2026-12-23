#include "MapEdits.h"

#if defined(WOWDECOMP_WORLD_EDIT)

#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "WoW/Source/WorldClient/CWorldMath.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapDoodadDef.h"
#include "WoW/Source/WorldClient/MapObj.h"
#include "WoW/Source/WorldClient/MapObjDef.h"
#include "WoW/Source/WorldClient/World.h"

namespace MapEdits {
    // Half size of the box shown for an object whose model has not loaded.
    static const float LOADING_EXTENT = 1.0f;

    bool GetBox(KIND kind, uint32_t id, CAaBox& box, C44Matrix& matrix) {
        CMapBaseObj* object = Find(kind, id);

        if (!object) {
            return false;
        }

        box.b = C3Vector(-LOADING_EXTENT, -LOADING_EXTENT, 0.0f);
        box.t = C3Vector(LOADING_EXTENT, LOADING_EXTENT, 2.0f * LOADING_EXTENT);

        if (kind == KIND_DOODAD) {
            CMapDoodadDef* doodad = static_cast<CMapDoodadDef*>(object);
            matrix = doodad->m_mat;

            if (doodad->m_model && doodad->m_model->IsLoaded(0, 0)) {
                box = doodad->m_model->GetBoundingBox();
            }

            return true;
        }

        CMapObjDef* building = static_cast<CMapObjDef*>(object);
        matrix = building->m_mat;

        if (building->m_owner && building->m_owner->m_isGroupLoaded) {
            building->m_owner->GetBounds(&box);
        }

        return true;
    }

    CMapObjDef* PickBuilding(const C3Vector& start, const C3Vector& end, float& distance) {
        C3Vector from = start;
        C3Vector to = end;
        float t = distance;
        CMapObj* mapObj = nullptr;
        CMapObjDef* building = nullptr;
        CMapObjDefGroup* group = nullptr;
        CMap::s_queryTag++;

        if (!CMap::VectorIntersect(&from, &to, WORLD_QUERY_WMO_RENDER, MAPOBJ_FLAG_NO_HITTEST, &t, nullptr, &mapObj, &building, &group) || !building || t >= distance) {
            return nullptr;
        }

        distance = t;
        return building;
    }

    static void AddToHitTest(CM2Model* model, void* owner) {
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

    bool Pick(const C3Vector& start, const C3Vector& end, const C3Vector& viewStart, const C3Vector& viewEnd, float& distance, KIND& kind, uint32_t& id) {
        bool found = false;
        float buildingDistance = distance;
        CMapObjDef* building = PickBuilding(start, end, buildingDistance);

        if (building && Find(KIND_BUILDING, building->m_hashval) == building && IsEditable(KIND_BUILDING, building->m_hashval)) {
            distance = buildingDistance;
            kind = KIND_BUILDING;
            id = building->m_hashval;
            found = true;
        }

        CM2Scene* scene = World::s_m2Scene;

        if (!scene) {
            return found;
        }

        C3Vector from = start;
        C3Vector to = end;
        scene->BeginHitTest();

        for (CMapDoodadDef* doodad = CMap::doodadDefHash.Head(); doodad; doodad = CMap::doodadDefHash.Next(doodad)) {
            CM2Model* model = doodad->m_model;

            // Doodads of a building share this table; only the map's own are found again by their id alone.
            if (model && (model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) && CWorldMath::VectorIntersectAABox2(doodad->m_bbox, from, to) && Find(KIND_DOODAD, doodad->m_hashval) == doodad) {
                AddToHitTest(model, doodad);
            }
        }

        float t = distance;
        CMapDoodadDef* hit = static_cast<CMapDoodadDef*>(scene->EndHitTest(viewStart, viewEnd, t, 0));

        if (hit && t < distance && IsEditable(KIND_DOODAD, hit->m_hashval)) {
            distance = t;
            kind = KIND_DOODAD;
            id = hit->m_hashval;
            found = true;
        }

        return found;
    }
}

#endif
