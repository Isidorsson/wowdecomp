#include "WorldEdit.h"

#if defined(WOWDECOMP_WORLD_EDIT)

#include <string>
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/Gxu/GxuDebugDraw.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Storm/H/storm.h"
#include "Engine/Source/Tempest/CAaBox.h"
#include "Engine/Source/Tempest/CAaSphere.h"
#include "Engine/Source/Tempest/CImVector.h"
#include "WoW/Common/ComponentCore/CharacterComponent.h"
#include "WoW/Common/ComponentCore/Types.h"
#include "WoW/Common/Types.h"
#include "WoW/Source/DB/DBClient/DBClient.h"
#include "WoW/Source/DB/Rec/ChrRacesRec.h"
#include "WoW/Source/DB/Rec/CreatureDisplayInfoExtraRec.h"
#include "WoW/Source/DB/Rec/CreatureDisplayInfoRec.h"
#include "WoW/Source/DB/Rec/CreatureFamilyRec.h"
#include "WoW/Source/DB/Rec/CreatureModelDataRec.h"
#include "WoW/Source/DB/Rec/GameObjectDisplayInfoRec.h"
#include "WoW/Source/DB/RetailRaceRecords.h"
#include "WoW/Source/Glue/ComponentData.h"
#include "WoW/Source/LiquidSystem/Liquid.h"
#include "WoW/Source/Object/GameObjectDef.h"
#include "WoW/Source/Object/ObjectClient/Object_C.h"
#include "WoW/Source/Object/ObjectClient/Types.h"
#include "WoW/Source/WorldClient/CMapBaseObjLink.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapEntity.h"
#include "WoW/Source/WorldClient/MapObj.h"
#include "WoW/Source/WorldClient/MapObjDef.h"
#include "WoW/Source/WorldClient/World.h"

// What is about to be placed, shown under the mouse: a see-through model for a prop, a game object or an NPC, and a
// solid one in a green box for a building, which the client cannot draw see-through. Nothing in the world meets it.
namespace WorldEdit {
    // At 0.55 and above a model would also be drawn into the shadow map.
    static const float GHOST_ALPHA = 0.54f;
    static const float GHOST_GLOW = 0.4f;

    struct Ghost {
        CM2Model* m_model = nullptr;
        CMapEntity* m_entity = nullptr;
        CCharacterComponent* m_component = nullptr;
        const CreatureDisplayInfoExtraRec* m_extra = nullptr; // what the model is still to be dressed in
        float m_scale = 1.0f;
        bool m_closed = false;  // takes the pose of a closed game object
        bool m_started = false; // the model has loaded and plays its animation

        std::string m_buildingFile;
        CMapObjDef* m_building = nullptr;
        bool m_moved = false;
        C3Vector m_point = C3Vector(0.0f, 0.0f, 0.0f);
        float m_yaw = 0.0f;
    };

    static Ghost s_ghost;

    static bool HasExtension(const char* file, const char* wanted) {
        const char* extension = SStrChrR(file, '.');
        return extension && !SStrCmpI(extension, wanted, STORM_MAX_STR);
    }

    // The client makes the error cube of a model it cannot find. An .mdx or .mdl name stands for an .m2 file.
    static bool ModelExists(const char* file) {
        if (HasExtension(file, ".m2")) {
            return SFile::FileExists(file) != 0;
        }

        if (!HasExtension(file, ".mdx") && !HasExtension(file, ".mdl")) {
            return false;
        }

        std::string name = file;
        name.replace(name.size() - 3, 3, "m2");
        return SFile::FileExists(name.c_str()) != 0;
    }

    bool IsGhost(const CMapObjDef* building) {
        return building && building == s_ghost.m_building;
    }

    void ClearGhost() {
        // The component, the entity and this file each hold a reference to the model.
        if (s_ghost.m_component) {
            CCharacterComponent::FreeComponent(s_ghost.m_component);
        }

        if (s_ghost.m_entity) {
            World::ObjectDestroy(s_ghost.m_entity);
        }

        if (s_ghost.m_model) {
            s_ghost.m_model->Release();
        }

        if (s_ghost.m_building) {
            CWorld::ObjectDestroy(s_ghost.m_building);
        }

        s_ghost = Ghost();
    }

    // Hidden until ShowGhost finds it loaded. Without the COLLIDABLE flag no ray, unit or camera meets it.
    static bool CreateModelGhost(const char* file, float alpha, uint32_t flags) {
        // The world's light, which an entity takes on, exists only while a map is loaded.
        if (!World::s_m2Scene || !CMap::bActive || !ModelExists(file)) {
            return false;
        }

        CM2Model* model = World::s_m2Scene->CreateModel(file, 0);

        if (!model) {
            return false;
        }

        // m_baseAlpha would leave particles and ribbons solid.
        model->m_fadeAlpha = alpha;
        // See-through and unlit at night it would be hard to make out.
        model->m_emissiveTintR = GHOST_GLOW;
        model->m_emissiveTintG = GHOST_GLOW;
        model->m_emissiveTintB = GHOST_GLOW;
        s_ghost.m_model = model;
        s_ghost.m_entity = CMap::ObjectCreate(model, nullptr, nullptr, 0, 0, flags | MAP_OBJECT_CREATE_FLAG_NO_BLOB_SHADOW);
        World::ObjectSetHidden(s_ghost.m_entity, 1);
        return true;
    }

    bool SetGhostModel(TARGET kind, const char* file) {
        ClearGhost();

        if (kind == TARGET_DOODAD) {
            return CreateModelGhost(file, GHOST_ALPHA, MAP_OBJECT_CREATE_FLAG_LINK_MULTIPLE_WMO_GROUPS);
        }

        if (kind == TARGET_BUILDING && MapEdits::HasBuildingFiles(file)) {
            s_ghost.m_buildingFile = file;
            return true;
        }

        return false;
    }

    // The types that may be a building: CGGameObject_C::GetModelFileName leaves them to CWorld::ObjectCreate, which does
    // not scale them.
    static bool IsBuildingType(uint32_t type) {
        switch (type) {
            case TYPE_TRANSPORT:
            case TYPE_MAP_OBJECT:
            case TYPE_MO_TRANSPORT:
            case TYPE_DESTRUCTIBLE_BUILDING:
            case TYPE_TRAPDOOR:
                return true;
            default:
                return false;
        }
    }

    void SetGhostObject(uint32_t displayId, float scale, uint32_t type) {
        ClearGhost();
        const GameObjectDisplayInfoRec* display = g_gameObjectDisplayInfoDB.GetRecord(static_cast<int32_t>(displayId));

        if (!display || !display->m_modelName) {
            return;
        }

        bool buildingType = IsBuildingType(type);

        if (buildingType && MapEdits::HasBuildingFiles(display->m_modelName)) {
            s_ghost.m_buildingFile = display->m_modelName;
        } else if (CreateModelGhost(display->m_modelName, GHOST_ALPHA, MAP_OBJECT_CREATE_FLAG_LINK_MULTIPLE_WMO_GROUPS)) {
            s_ghost.m_scale = !buildingType && scale > 0.0f ? scale : 1.0f;
            s_ghost.m_closed = !buildingType;
        }
    }

    // As CGUnit_C::GetModelScale, for a unit that is not there. An NPC of a family takes the family's scale when that is
    // the larger one, pet or not.
    static float CreatureScale(const CreatureDisplayInfoRec* display, const CreatureModelDataRec* modelData, int32_t familyId, int32_t level) {
        float raceScale = 1.0f;
        const CreatureDisplayInfoExtraRec* extra = g_creatureDisplayInfoExtraDB.GetRecord(display->m_extendedDisplayInfoID);
        const ChrRacesRec* race = extra ? g_chrRacesDB.GetRecord(extra->m_displayRaceID) : nullptr;

        if (race) {
            int32_t raceDisplayId = 0;

            if (extra->m_displaySexID == UNITSEX_MALE) {
                raceDisplayId = race->m_maleDisplayID;
            } else if (extra->m_displaySexID == UNITSEX_FEMALE) {
                raceDisplayId = race->m_femaleDisplayID;
            }

            const CreatureDisplayInfoRec* raceDisplay = g_creatureDisplayInfoDB.GetRecord(raceDisplayId);

            if (raceDisplay) {
                raceScale = raceDisplay->m_creatureModelScale;
            }
        }

        float scale = raceScale * display->m_creatureModelScale * modelData->m_modelScale;

        if (scale <= 0.0f) {
            scale = 1.0f;
        }

        const CreatureFamilyRec* family = g_creatureFamilyDB.GetRecord(familyId);

        if (!family) {
            return scale;
        }

        int32_t range = family->m_maxScaleLevel - family->m_minScaleLevel;
        int32_t delta = level < family->m_minScaleLevel ? 0 : level - family->m_minScaleLevel;

        if (delta > range) {
            delta = range;
        }

        float fraction = range ? static_cast<float>(delta) / range : 0.0f;
        float familyScale = fraction * (family->m_maxScale - family->m_minScale) + family->m_minScale;
        return familyScale > scale ? familyScale : scale;
    }

    void SetGhostCreature(uint32_t displayId, float scale, int32_t family, int32_t level) {
        ClearGhost();
        const CreatureDisplayInfoRec* display = g_creatureDisplayInfoDB.GetRecord(static_cast<int32_t>(displayId));
        const CreatureModelDataRec* modelData = display ? g_creatureModelDataDB.GetRecord(display->m_modelID) : nullptr;

        // One that is invisible in the world leaves the mark to show the place.
        if (!modelData || !modelData->m_modelName || display->m_creatureModelAlpha <= 0) {
            return;
        }

        float alpha = GHOST_ALPHA * display->m_creatureModelAlpha / 255.0f;

        // Linked to one room only, as a unit is: LINK_MULTIPLE_WMO_GROUPS would make the shadow map take it for scenery.
        if (!CreateModelGhost(modelData->m_modelName, alpha, MAP_OBJECT_CREATE_FLAG_USE_CHARACTER_AMBIENT)) {
            return;
        }

        CCharacterComponent::ApplyMonsterGeosets(s_ghost.m_model, display);
        CCharacterComponent::ReplaceMonsterSkin(s_ghost.m_model, display, modelData);

        // The server does the same for a template without a scale.
        if (!(scale > 0.0f)) {
            scale = display->m_creatureModelScale > 0.0f ? display->m_creatureModelScale : 1.0f;
        }

        s_ghost.m_scale = CreatureScale(display, modelData, family, level) * scale;
        s_ghost.m_extra = g_creatureDisplayInfoExtraDB.GetRecord(display->m_extendedDisplayInfoID);
    }

    // As CGUnit_C::InitializeExtendedDisplay: the skin, hair and armor of an NPC with a player's model. One that this
    // leaves undressed is so in the world too.
    static void DressGhost(const CreatureDisplayInfoExtraRec* extra) {
        const char* bakeName = extra->m_bakeName;

        if (!bakeName || !*bakeName || !CCharacterComponent::RaceFitsTables(extra->m_displayRaceID, extra->m_displaySexID)) {
            return;
        }

        CCharacterComponent* component = CCharacterComponent::AllocComponent();

        if (!component) {
            return;
        }

        ComponentData data;
        data.m_preferences.m_raceID = extra->m_displayRaceID;
        data.m_preferences.m_sexID = extra->m_displaySexID;
        data.m_preferences.m_classId = CLASS_WARRIOR;
        data.m_preferences.m_skinID = extra->m_skinID;
        data.m_preferences.m_faceId = extra->m_faceID;
        data.m_preferences.m_hairStyleId = extra->m_hairStyleID;
        data.m_preferences.m_hairColorId = extra->m_hairColorID;
        data.m_preferences.m_facialHairId = extra->m_facialHairID;
        data.m_flags |= ComponentData::DATA_FLAGS::NPC_SKIN;
        SStrPrintf(data.m_npcSkinTexture, sizeof(data.m_npcSkinTexture), "%s%s", "Textures\\BakedNpcTextures\\", bakeName);
        data.m_model = s_ghost.m_model;

        if (ChrRaceNeedsCharSections(data.m_preferences.m_raceID, true)) {
            CCharacterComponent::ValidateComponentData(&data, COMPONENT_CONTEXT_2);
        }

        // The component releases it, also when Init fails.
        data.m_model->m_refCount++;

        if (!component->Init(&data, nullptr)) {
            CCharacterComponent::FreeComponent(component);
            return;
        }

        for (int32_t i = 0; i < NUM_CREATURE_DISPLAY_EXTRA_ITEMS; i++) {
            if (extra->m_npcitemDisplay[i]) {
                component->AddItem(static_cast<ITEM_SLOT>(i), extra->m_npcitemDisplay[i], 0);
            }
        }

        s_ghost.m_component = component;
    }

    // Only for a loaded model: HasSequence waits for the file.
    static void StartAnimation() {
        CM2Model* model = s_ghost.m_model;
        uint32_t sequence = ANIM_STAND;
        float speed = 1.0f;

        // As CGGameObject_C_TypeAnimated::SetSequence shows a closed one: the start of its opening when it has no other.
        if (s_ghost.m_closed) {
            if (model->HasSequence(ANIM_GAMEOBJ_CLOSED) || model->HasSequence(ANIM_GAMEOBJ_CLOSE)) {
                sequence = ANIM_GAMEOBJ_CLOSED;
            } else if (model->HasSequence(ANIM_GAMEOBJ_OPEN)) {
                sequence = ANIM_GAMEOBJ_OPEN;
                speed = 0.0f;
            }
        }

        model->SetBoneSequence(M2_KEY_BONE_NONE, sequence, M2_RANDOM_VARIATION, 0, speed, 1, 1);
    }

    static bool ShowModel(const C3Vector& point, float yaw) {
        CM2Model* model = s_ghost.m_model;

        if (!model->IsLoaded(0, 0)) {
            return false;
        }

        if (!s_ghost.m_started) {
            s_ghost.m_started = true;
            StartAnimation();

            if (s_ghost.m_extra) {
                DressGhost(s_ghost.m_extra);
            }
        }

        // Its skin is still being put together.
        if (s_ghost.m_component && !s_ghost.m_component->RenderPrep(0)) {
            World::ObjectSetHidden(s_ghost.m_entity, 1);
            return false;
        }

        MapEdits::Placement placement = { point, yaw, 0.0f, 0.0f, s_ghost.m_scale };
        C44Matrix matrix = MapEdits::BuildMatrix(placement);
        CAaBox box = model->GetBoundingBox();
        CAaSphere sphere = model->GetBoundingSphere();
        C3Vector center = sphere.c;
        model->SetWorldTransform(matrix);
        CMap::ObjectUpdate(s_ghost.m_entity, matrix, box, sphere, center, false, 0xFFFFFFFF);
        World::ObjectSetHidden(s_ghost.m_entity, 0);
        // Blends its light to that of the place, and links it again after the chunk or building it was in has unloaded.
        World::TickObject(s_ghost.m_entity);
        return true;
    }

    static bool ShowBuilding(const C3Vector& point, float yaw) {
        if (!s_ghost.m_building) {
            if (!CMap::bActive) {
                return false;
            }

            s_ghost.m_building = static_cast<CMapObjDef*>(CWorld::ObjectCreate(s_ghost.m_buildingFile.c_str(), point, yaw, 0, 0, 0, 0, nullptr, nullptr, 0));
            World::ObjectEnableCollision(s_ghost.m_building, 0);
            // Keeps the props of a destructible building out of its rooms (CMap::LinkDoodadDefToMapObjDefs).
            s_ghost.m_building->m_flags = static_cast<MapObjFlag>(s_ghost.m_building->m_flags | MAPOBJ_FLAG_MAPOBJDEF);
        }

        CMapObjDef* building = s_ghost.m_building;

        // The first update is needed even in place: it marks the building as one that moves, and only those are still
        // drawn while the camera is inside another building.
        if (!s_ghost.m_moved || point.x != s_ghost.m_point.x || point.y != s_ghost.m_point.y || point.z != s_ghost.m_point.z || yaw != s_ghost.m_yaw) {
            World::ObjectUpdate(static_cast<CMapBaseObj*>(building), &point, yaw, 0.0f, 0.0f, 0);
            s_ghost.m_moved = true;
            s_ghost.m_point = point;
            s_ghost.m_yaw = yaw;
        }

        // A room's water keeps the place it had when it was first drawn.
        for (CMapBaseObjLink* link = building->m_mapObjDefGroupLinkList.Head(); link; link = building->m_mapObjDefGroupLinkList.Next(link)) {
            CMapObjDefGroup* room = static_cast<CMapObjDefGroup*>(link->m_owner);

            if (room->m_liquidInstance) {
                room->m_liquidInstance->m_transform = building->m_mat;
                room->m_liquidInstance->m_bounds = room->m_sphere;
            }
        }

        World::ObjectSetRenderEnabled(building, 1);

        // One without rooms has nothing to draw.
        if (!building->m_owner->m_isGroupLoaded || !building->m_owner->m_mapObjGroupCount) {
            return false;
        }

        CAaBox box;
        building->m_owner->GetBounds(&box);
        GxuDebugDrawBoxLines(box.b, box.t, building->m_mat, CImVector(0x40, 0xFF, 0x40, 0xFF), GXUDEBUGSTYLE_SOLID);
        return true;
    }

    bool ShowGhost(const C3Vector& point, float yaw) {
        if (s_ghost.m_entity) {
            return ShowModel(point, yaw);
        }

        if (!s_ghost.m_buildingFile.empty()) {
            return ShowBuilding(point, yaw);
        }

        return false;
    }

    void HideGhost() {
        if (s_ghost.m_entity) {
            World::ObjectSetHidden(s_ghost.m_entity, 1);
        }

        if (s_ghost.m_building) {
            World::ObjectSetRenderEnabled(s_ghost.m_building, 0);
        }
    }
}

#endif
