#include "MapEdits.h"

#if defined(WOWDECOMP_WORLD_EDIT)

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Storm/H/storm.h"
#include "WoW/Source/LiquidSystem/Liquid.h"
#include "WoW/Source/Ui/WorldEdit.h"
#include "WoW/Source/WorldClient/CMapBaseObjLink.h"
#include "WoW/Source/WorldClient/CWorldMath.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapArea.h"
#include "WoW/Source/WorldClient/MapChunk.h"
#include "WoW/Source/WorldClient/MapDoodadDef.h"
#include "WoW/Source/WorldClient/MapObj.h"
#include "WoW/Source/WorldClient/MapObjDef.h"
#include "WoW/Source/WorldClient/World.h"

#if defined(WOWDECOMP_RETAIL_ASSETS)
#include "WoW/Source/WorldClient/ModernWmo.h"
#endif

namespace MapEdits {
    static const float MAP_ORIGIN = 17066.666f;
    static const float CHUNK_SIZE = 33.333332f;
    static const float PI = 3.1415927f;
    static const float DEGREES = 57.295780f;
    static const float DOODAD_SCALE_UNITS = 1024.0f;
    static const float MIN_SCALE = 0.01f;
    static const float MAX_SCALE = 63.0f;
    // Box half size of an object whose model has not loaded, so it lands in the chunk under it.
    static const float UNKNOWN_EXTENT = 1.0f;

    typedef std::map<uint64_t, Edit> EditMap;

    static std::map<int32_t, EditMap> s_edits;
    // Edited doodads waiting for their model and for the rooms of the building they stand in, if any, to load.
    static std::vector<uint32_t> s_unsettled;

    static uint64_t Key(KIND kind, uint32_t id) {
        return (static_cast<uint64_t>(kind) << 32) | id;
    }

    static EditMap& Current() {
        return s_edits[s_mapId];
    }

    static const Edit* FindEdit(KIND kind, uint32_t id) {
        EditMap& edits = Current();
        auto it = edits.find(Key(kind, id));
        return it == edits.end() ? nullptr : &it->second;
    }

    static CMapDoodadDef* FindDoodad(uint32_t id) {
        HASHKEY_DWORD key = { 0 };
        return CMap::doodadDefHash.Ptr(id, key);
    }

    static CMapObjDef* FindBuilding(uint32_t id) {
        return CMap::mapObjDefHash.Ptr(id, CMap::s_mapObjDefHashKey);
    }

    CMapBaseObj* Find(KIND kind, uint32_t id) {
        return kind == KIND_DOODAD ? static_cast<CMapBaseObj*>(FindDoodad(id)) : static_cast<CMapBaseObj*>(FindBuilding(id));
    }

    // The ADT stores x and z from the map's corner and y as height.
    static C3Vector FileToWorld(const C3Vector& file) {
        return C3Vector(MAP_ORIGIN - file.z, MAP_ORIGIN - file.x, file.y);
    }

    static C3Vector WorldToFile(const C3Vector& world) {
        return C3Vector(MAP_ORIGIN - world.y, world.z, MAP_ORIGIN - world.x);
    }

    static void ReadFilePlacement(const C3Vector& position, const C3Vector& rotation, float scale, Placement& out) {
        out.m_position = FileToWorld(position);
        out.m_yaw = rotation.y / DEGREES + PI;
        out.m_pitch = rotation.x / DEGREES;
        out.m_roll = rotation.z / DEGREES;
        out.m_scale = scale;
    }

    static C3Vector FileRotation(const Placement& placement) {
        return C3Vector(placement.m_pitch * DEGREES, (placement.m_yaw - PI) * DEGREES, placement.m_roll * DEGREES);
    }

    C44Matrix BuildMatrix(const Placement& placement) {
        C44Matrix matrix;
        matrix.d0 = placement.m_position.x;
        matrix.d1 = placement.m_position.y;
        matrix.d2 = placement.m_position.z;
        matrix.RotateAroundZ(placement.m_yaw);
        matrix.RotateAroundY(placement.m_pitch);
        matrix.RotateAroundX(placement.m_roll);

        if (placement.m_scale != 1.0f) {
            matrix.Scale(placement.m_scale);
        }

        return matrix;
    }

    void SetAngles(Placement& placement, const C44Matrix& matrix) {
        // Rows are the object's x, y and z axes in the world.
        float length = sqrtf(matrix.a0 * matrix.a0 + matrix.a1 * matrix.a1 + matrix.a2 * matrix.a2);

        if (length <= 0.0f) {
            return;
        }

        float down = std::min(std::max(-matrix.a2 / length, -1.0f), 1.0f);
        placement.m_pitch = asinf(down);

        if (fabsf(down) < 0.99999f) {
            placement.m_yaw = atan2f(matrix.a1, matrix.a0);
            placement.m_roll = atan2f(matrix.b2, matrix.c2);
        } else {
            // Pointing straight up or down: yaw and roll turn the same way, so yaw takes it all.
            placement.m_yaw = atan2f(-matrix.b0, matrix.b1);
            placement.m_roll = 0.0f;
        }
    }

    // Map files also name their files with forward slashes, and models .mdx or .mdl, though the file is an .m2.
    static std::string GameFile(KIND kind, const char* file) {
        std::string out = file;
        std::replace(out.begin(), out.end(), '/', '\\');
        size_t dot = out.rfind('.');

        if (kind == KIND_DOODAD && dot != std::string::npos && (!SStrCmpI(&out[dot], ".mdx", STORM_MAX_STR) || !SStrCmpI(&out[dot], ".mdl", STORM_MAX_STR))) {
            out.replace(dot, std::string::npos, ".m2");
        }

        return out;
    }

    static bool HasRoomFiles(const char* file, const uint8_t* root, uint32_t size) {
        static const uint32_t HEADER_TAG = 0x4D4F4844; // MOHD: material count, room count, ...
        uint32_t rooms = 0;

        for (uint32_t at = 0; size - at >= 16;) {
            uint32_t chunk[4]; // tag, length and the first two values
            memcpy(chunk, root + at, sizeof(chunk));

            if (chunk[0] == HEADER_TAG) {
                rooms = chunk[3];
                break;
            }

            if (chunk[1] > size - at - 8) {
                return false;
            }

            at += 8 + chunk[1];
        }

        if (!rooms) {
            return false;
        }

#if defined(WOWDECOMP_RETAIL_ASSETS)
        // The building of a later client is rebuilt, and a room of it that is missing is left empty.
        if (!ModernWmo::IsClientRoot(root, size)) {
            return true;
        }
#endif

        std::string stem(file, strrchr(file, '.') - file);

        for (uint32_t i = 0; i < rooms; i++) {
            char end[20];
            SStrPrintf(end, sizeof(end), "_%03u.wmo", i);

            if (!SFile::FileExists((stem + end).c_str())) {
                return false;
            }
        }

        return true;
    }

    bool HasBuildingFiles(const char* file) {
        static std::map<std::string, bool> s_known; // every chunk under a building asks again
        const char* extension = SStrChrR(file, '.');

        if (!extension || SStrCmpI(extension, ".wmo", STORM_MAX_STR)) {
            return false;
        }

        auto known = s_known.find(file);

        if (known != s_known.end()) {
            return known->second;
        }

        void* root = nullptr;
        uint32_t size = 0;
        bool complete = false;

        if (SFile::FileExists(file) && SFile::LoadFile(file, &root, &size, 0, nullptr)) {
            complete = HasRoomFiles(file, static_cast<const uint8_t*>(root), size);
            SFile::Unload(root);
        }

        s_known[file] = complete;
        return complete;
    }

    static bool FindFileEntry(KIND kind, uint32_t id, Edit* out) {
        for (CMapArea* area : CMap::m_areaTable) {
            if (!area || area->m_asyncObject || !area->m_header) {
                continue;
            }

            for (int32_t i = 0; kind == KIND_DOODAD && i < area->m_doodadDefCount; i++) {
                const SMDoodadDef& def = area->m_doodadDef[i];

                if (def.m_uniqueId != id) {
                    continue;
                }

                if (out) {
                    out->m_file = GameFile(kind, &area->m_m2FileNames[area->m_modelFilenamesOffsets[def.m_nameId]]);
                    ReadFilePlacement(def.m_position, def.m_rotation, def.m_scale / DOODAD_SCALE_UNITS, out->m_placement);
                    out->m_bounds.b = out->m_placement.m_position;
                    out->m_bounds.t = out->m_placement.m_position;
                    out->m_doodadSet = 0;
                    out->m_nameSet = 0;
                }

                return true;
            }

            for (int32_t i = 0; kind == KIND_BUILDING && i < area->m_mapObjDefCount; i++) {
                const SMMapObjDef& def = area->m_mapObjDef[i];

                if (def.m_uniqueId != id || (def.m_flags & SMMapObjDef::F_DESTROYABLE)) {
                    continue;
                }

                if (out) {
                    out->m_file = GameFile(kind, &area->m_wmoFileNames[area->m_wmoFilenamesOffsets[def.m_nameId]]);
                    ReadFilePlacement(def.m_position, def.m_rotation, 1.0f, out->m_placement);
                    out->m_bounds.b = C3Vector(MAP_ORIGIN - def.m_extents.t.z, MAP_ORIGIN - def.m_extents.t.x, def.m_extents.b.y);
                    out->m_bounds.t = C3Vector(MAP_ORIGIN - def.m_extents.b.z, MAP_ORIGIN - def.m_extents.b.x, def.m_extents.t.y);
                    out->m_doodadSet = def.m_doodadSet;
                    out->m_nameSet = def.m_nameSet;
                }

                return true;
            }
        }

        return false;
    }

    static void FreeLinks(CMapBaseObj* object) {
        for (CMapBaseObjLink* link = object->m_parentLinkList.Head(); link;) {
            CMapBaseObjLink* next = object->m_parentLinkList.Next(link);
            CMap::FreeBaseObjLink(link);
            link = next;
        }
    }

    // The map's doodads that stand in the building's rooms. The building's own have its id + 1 as their key.
    static std::vector<CMapDoodadDef*> FindGuests(CMapObjDef* building) {
        std::vector<CMapDoodadDef*> guests;

        for (CMapBaseObjLink* link = building->m_mapObjDefGroupLinkList.Head(); link; link = building->m_mapObjDefGroupLinkList.Next(link)) {
            CMapObjDefGroup* room = static_cast<CMapObjDefGroup*>(link->m_owner);

            for (CMapBaseObjLink* doodadLink = room->m_doodadDefLinkList.Head(); doodadLink; doodadLink = room->m_doodadDefLinkList.Next(doodadLink)) {
                CMapDoodadDef* doodad = static_cast<CMapDoodadDef*>(doodadLink->m_owner);

                if (!doodad->m_key.m_key && std::find(guests.begin(), guests.end(), doodad) == guests.end()) {
                    guests.push_back(doodad);
                }
            }
        }

        return guests;
    }

    static void KeepDoodad(CMapDoodadDef* doodad, const C44Matrix& matrix);

    // Frees the object when no chunk or building holds it any more. Doodads in a freed building stay in the world.
    static void PurgeIfLoose(KIND kind, CMapBaseObj* object) {
        if (object->m_parentLinkList.Head()) {
            return;
        }

        if (kind == KIND_DOODAD) {
            CMapDoodadDef::Purge(static_cast<CMapDoodadDef*>(object));
            return;
        }

        CMapObjDef* building = static_cast<CMapObjDef*>(object);
        std::vector<CMapDoodadDef*> guests = FindGuests(building);

        // A doodad that is still counted outlives its room.
        for (CMapDoodadDef* doodad : guests) {
            doodad->m_refCount++;
        }

        CMap::PurgeMapObjDef(building);

        for (CMapDoodadDef* doodad : guests) {
            doodad->m_refCount--;
            KeepDoodad(doodad, doodad->m_mat);
        }
    }

    static void RemoveFromWorld(KIND kind, uint32_t id) {
        CMapBaseObj* object = Find(kind, id);

        if (object) {
            FreeLinks(object);
            PurgeIfLoose(kind, object);
        }
    }

    static int32_t ChunkIndex(float coordinate) {
        return static_cast<int32_t>(floorf((MAP_ORIGIN - coordinate) / CHUNK_SIZE));
    }

    static bool Holds(CMapBaseObj* object, CMapChunk* chunk) {
        for (CMapBaseObjLink* link = object->m_parentLinkList.Head(); link; link = object->m_parentLinkList.Next(link)) {
            if (link->m_ref == chunk) {
                return true;
            }
        }

        return false;
    }

    static void LinkToChunk(KIND kind, CMapBaseObj* object, CMapChunk* chunk) {
        if (Holds(object, chunk)) {
            return;
        }

        CMapBaseObjLink* link = CMap::AllocBaseObjLink(object);
        link->m_ref = chunk;

        if (kind == KIND_DOODAD) {
            chunk->m_doodadDefLinkList.LinkToTail(link);
            object->m_flags = static_cast<MapObjFlag>(object->m_flags | MAPOBJ_FLAG_EXTERIOR);
        } else {
            chunk->m_mapObjDefLinkList.LinkToTail(link);
        }
    }

    // The loaded chunks a box touches, at any height.
    static std::vector<CMapChunk*> LoadedChunks(const CAaBox& bounds) {
        std::vector<CMapChunk*> chunks;

        for (int32_t row = std::max(ChunkIndex(bounds.t.x), 0); row <= std::min(ChunkIndex(bounds.b.x), 1023); row++) {
            for (int32_t col = std::max(ChunkIndex(bounds.t.y), 0); col <= std::min(ChunkIndex(bounds.b.y), 1023); col++) {
                CMapArea* area = CMap::GetAreaForChunk(col, row);
                CMapChunk* chunk = area && !area->m_asyncObject ? area->GetChunk(col, row) : nullptr;

                if (chunk) {
                    chunks.push_back(chunk);
                }
            }
        }

        return chunks;
    }

    static void LinkToLoadedChunks(KIND kind, CMapBaseObj* object, const CAaBox& bounds) {
        for (CMapChunk* chunk : LoadedChunks(bounds)) {
            LinkToChunk(kind, object, chunk);
        }
    }

    static CAaBox UsableBounds(const Edit& edit) {
        CAaBox box = edit.m_bounds;
        const C3Vector& position = edit.m_placement.m_position;

        if (box.t.x - box.b.x > 0.01f && box.t.y - box.b.y > 0.01f) {
            return box;
        }

        box.b = C3Vector(position.x - UNKNOWN_EXTENT, position.y - UNKNOWN_EXTENT, position.z - UNKNOWN_EXTENT);
        box.t = C3Vector(position.x + UNKNOWN_EXTENT, position.y + UNKNOWN_EXTENT, position.z + UNKNOWN_EXTENT);
        return box;
    }

    static void Unsettle(uint32_t id) {
        if (std::find(s_unsettled.begin(), s_unsettled.end(), id) == s_unsettled.end()) {
            s_unsettled.push_back(id);
        }
    }

    // A building came or moved: the edited doodads in its box may now stand in one of its rooms.
    static void UnsettleIn(const CAaBox& box) {
        for (const auto& entry : Current()) {
            CMapDoodadDef* doodad = entry.second.m_kind == KIND_DOODAD ? FindDoodad(entry.second.m_id) : nullptr;

            if (doodad && doodad->m_bbox.Intersects(box)) {
                Unsettle(entry.second.m_id);
            }
        }
    }

    // Null for a building the client cannot load.
    static CMapBaseObj* Create(const Edit& edit) {
        C3Vector center(MAP_ORIGIN, MAP_ORIGIN, 0.0f);

        if (edit.m_kind == KIND_DOODAD) {
            SMDoodadDef def = {};
            def.m_uniqueId = edit.m_id;
            def.m_position = WorldToFile(edit.m_placement.m_position);
            def.m_rotation = FileRotation(edit.m_placement);
            def.m_scale = static_cast<uint16_t>(lroundf(std::min(std::max(edit.m_placement.m_scale, MIN_SCALE), MAX_SCALE) * DOODAD_SCALE_UNITS));
            CMapDoodadDef* doodad = CMap::CreateDoodadDef(edit.m_file.c_str(), &def, &center);
            doodad->m_diffuseLightScale = 1.0f;
            Unsettle(edit.m_id);
            return doodad;
        }

        if (!HasBuildingFiles(edit.m_file.c_str())) {
            return nullptr;
        }

        CAaBox bounds = UsableBounds(edit);
        UnsettleIn(bounds);
        SMMapObjDef def = {};
        def.m_uniqueId = edit.m_id;
        def.m_position = WorldToFile(edit.m_placement.m_position);
        def.m_rotation = FileRotation(edit.m_placement);
        def.m_extents.b = C3Vector(MAP_ORIGIN - bounds.t.y, bounds.b.z, MAP_ORIGIN - bounds.t.x);
        def.m_extents.t = C3Vector(MAP_ORIGIN - bounds.b.y, bounds.t.z, MAP_ORIGIN - bounds.b.x);
        def.m_doodadSet = edit.m_doodadSet;
        def.m_nameSet = edit.m_nameSet;
        std::vector<char> file(edit.m_file.begin(), edit.m_file.end());
        file.push_back('\0');
        return CMap::CreateMapObjDef(file.data(), &def, &center, true);
    }

    static C44Matrix DoodadMatrix(const Placement& placement) {
        Placement clamped = placement;
        clamped.m_scale = std::min(std::max(placement.m_scale, MIN_SCALE), MAX_SCALE);
        return BuildMatrix(clamped);
    }

    static void PlaceDoodad(CMapDoodadDef* doodad, const C44Matrix& matrix) {
        // Rooms are looked for from the middle of the model, which is only known once it has loaded.
        doodad->m_vec2 = C3Vector(matrix.d0, matrix.d1, matrix.d2);
        CMap::UpdateDoodadDefTransform(doodad, matrix);
        // A doodad linked into a room gets this flag, which stops its room or chunk from freeing it: that is for
        // objects someone else owns, and nobody owns these.
        doodad->m_flags = static_cast<MapObjFlag>(doodad->m_flags & ~MAPOBJ_FLAG_IN_MAPOBJ);
    }

    // As PlaceDoodad, but one below the ground, which no chunk takes, still stays as long as a chunk over it is loaded.
    static void KeepDoodad(CMapDoodadDef* doodad, const C44Matrix& matrix) {
        PlaceDoodad(doodad, matrix);

        if (!doodad->m_parentLinkList.Head()) {
            LinkToLoadedChunks(KIND_DOODAD, doodad, doodad->m_bbox);
        }

        PurgeIfLoose(KIND_DOODAD, doodad);
    }

    static C44Matrix BuildingMatrix(const Placement& placement) {
        Placement unscaled = placement;
        unscaled.m_scale = 1.0f;
        return BuildMatrix(unscaled);
    }

    static void PlaceBuilding(CMapObjDef* building, const Placement& placement, const CAaBox& bounds) {
        // UpdateMatrix takes everything in the rooms along, and doodads that are not the building's to its origin.
        std::vector<CMapDoodadDef*> guests = FindGuests(building);
        std::vector<C44Matrix> places;

        for (CMapDoodadDef* doodad : guests) {
            places.push_back(doodad->m_mat);
        }

        // UpdateMatrix marks the building as one that moves, like a ship, which leaves it out of some world queries.
        uint32_t moving = building->m_flags & MAPOBJ_FLAG_NO_DEPTH_SORT;
        CMapObjDef::UpdateMatrix(building, BuildingMatrix(placement));
        building->m_flags = static_cast<MapObjFlag>((building->m_flags & ~MAPOBJ_FLAG_NO_DEPTH_SORT) | moving);

        if (!building->m_owner->m_isGroupLoaded) {
            building->m_bbox = bounds;
        }

        // A room's water keeps the place it had when it was first drawn.
        for (CMapBaseObjLink* link = building->m_mapObjDefGroupLinkList.Head(); link; link = building->m_mapObjDefGroupLinkList.Next(link)) {
            CMapObjDefGroup* room = static_cast<CMapObjDefGroup*>(link->m_owner);

            if (room->m_liquidInstance) {
                room->m_liquidInstance->m_transform = building->m_mat;
                room->m_liquidInstance->m_bounds = room->m_sphere;
            }
        }

        std::vector<CMapChunk*> chunks = LoadedChunks(building->m_bbox);

        for (CMapBaseObjLink* link = building->m_parentLinkList.Head(); link;) {
            CMapBaseObjLink* next = building->m_parentLinkList.Next(link);

            if (std::find(chunks.begin(), chunks.end(), link->m_ref) == chunks.end()) {
                CMap::FreeBaseObjLink(link);
            }

            link = next;
        }

        for (CMapChunk* chunk : chunks) {
            LinkToChunk(KIND_BUILDING, building, chunk);
        }

        for (size_t i = 0; i < guests.size(); i++) {
            KeepDoodad(guests[i], places[i]);
        }

        UnsettleIn(building->m_bbox);
    }

    static bool PreviewDoodad(CMapDoodadDef* doodad, const Placement& placement) {
        const uint32_t sides = MAPOBJ_FLAG_INTERIOR | MAPOBJ_FLAG_EXTERIOR;
        C44Matrix matrix = doodad->m_mat;
        uint32_t flags = doodad->m_flags & sides;
        uint32_t staticFlags = doodad->m_staticFlags;
        std::vector<CMapBaseObj*> holders;

        for (CMapBaseObjLink* link = doodad->m_parentLinkList.Head(); link; link = doodad->m_parentLinkList.Next(link)) {
            holders.push_back(link->m_ref);
        }

        PlaceDoodad(doodad, DoodadMatrix(placement));

        if (doodad->m_parentLinkList.Head()) {
            return true;
        }

        // Nothing holds it there. The map file may have put it where PlaceDoodad would not, so the old links go back.
        PlaceDoodad(doodad, matrix);
        FreeLinks(doodad);

        for (CMapBaseObj* holder : holders) {
            CMapBaseObjLink* link = CMap::AllocBaseObjLink(doodad);
            link->m_ref = holder;

            if (holder->m_type & CMapBaseObj::Type_Chunk) {
                static_cast<CMapChunk*>(holder)->m_doodadDefLinkList.LinkToTail(link);
            } else {
                static_cast<CMapObjDefGroup*>(holder)->m_doodadDefLinkList.LinkToTail(link);
            }
        }

        doodad->m_flags = static_cast<MapObjFlag>((doodad->m_flags & ~sides) | flags);
        doodad->m_staticFlags = staticFlags;
        return false;
    }

    bool Preview(KIND kind, uint32_t id, const Placement& placement) {
        CMapBaseObj* object = Find(kind, id);

        if (!object) {
            return false;
        }

        if (kind == KIND_DOODAD) {
            return PreviewDoodad(static_cast<CMapDoodadDef*>(object), placement);
        }

        CMapObjDef* building = static_cast<CMapObjDef*>(object);
        CAaBox box = building->m_bbox;

        if (building->m_owner->m_isGroupLoaded) {
            CAaBox local;
            building->m_owner->GetBounds(&local);
            C44Matrix matrix = BuildingMatrix(placement);
            CWorldMath::TransformAABox(matrix, local, box);
        }

        if (LoadedChunks(box).empty()) {
            return false;
        }

        PlaceBuilding(building, placement, box);
        return true;
    }

    static void Show(const Edit& edit) {
        CMapBaseObj* object = Find(edit.m_kind, edit.m_id);

        if (!object) {
            object = Create(edit);

            if (!object) {
                return;
            }

            LinkToLoadedChunks(edit.m_kind, object, UsableBounds(edit));
            PurgeIfLoose(edit.m_kind, object);
            return;
        }

        if (edit.m_kind == KIND_DOODAD) {
            Unsettle(edit.m_id);
            KeepDoodad(static_cast<CMapDoodadDef*>(object), DoodadMatrix(edit.m_placement));
        } else {
            PlaceBuilding(static_cast<CMapObjDef*>(object), edit.m_placement, UsableBounds(edit));
            PurgeIfLoose(edit.m_kind, object);
        }
    }

    void Set(int32_t mapId, const Edit& edit) {
        EditMap& edits = s_edits[mapId];
        auto it = edits.find(Key(edit.m_kind, edit.m_id));
        std::string file = GameFile(edit.m_kind, edit.m_file.c_str());
        bool fileChanged = it != edits.end() && SStrCmpI(it->second.m_file.c_str(), file.c_str(), STORM_MAX_STR) != 0;
        Edit& stored = edits[Key(edit.m_kind, edit.m_id)];
        stored = edit;
        stored.m_file = file;

        if (mapId != s_mapId || CMap::bDungeon) {
            return;
        }

        if (edit.m_hidden || fileChanged) {
            RemoveFromWorld(edit.m_kind, edit.m_id);
        }

        if (!edit.m_hidden) {
            Show(stored);
        }
    }

    // Puts back what the map files say.
    static void Restore(KIND kind, uint32_t id) {
        Edit original;
        original.m_kind = kind;
        original.m_id = id;
        original.m_hidden = false;

        if (!FindFileEntry(kind, id, &original)) {
            RemoveFromWorld(kind, id);
            return;
        }

        Show(original);
    }

    void Remove(int32_t mapId, KIND kind, uint32_t id) {
        if (s_edits[mapId].erase(Key(kind, id)) && mapId == s_mapId && !CMap::bDungeon) {
            Restore(kind, id);
        }
    }

    void Clear(int32_t mapId) {
        EditMap old;
        old.swap(s_edits[mapId]);

        if (mapId != s_mapId || CMap::bDungeon) {
            return;
        }

        for (const auto& entry : old) {
            Restore(entry.second.m_kind, entry.second.m_id);
        }
    }

    uint32_t Count(int32_t mapId) {
        return static_cast<uint32_t>(s_edits[mapId].size());
    }

    // Takes the edited objects the map file just put in this chunk out of it again.
    template <class List>
    static void DropEdited(KIND kind, List& links) {
        for (CMapBaseObjLink* link = links.Head(); link;) {
            CMapBaseObjLink* next = links.Next(link);
            CMapBaseObj* object = link->m_owner;
            uint32_t id = kind == KIND_DOODAD ? static_cast<CMapDoodadDef*>(object)->m_hashval : static_cast<CMapObjDef*>(object)->m_hashval;

            if (Find(kind, id) == object && FindEdit(kind, id)) {
                CMap::FreeBaseObjLink(link);
                PurgeIfLoose(kind, object);
            }

            link = next;
        }
    }

    void OnChunkRefs(CMapChunk* chunk) {
        EditMap& edits = Current();

        if (edits.empty()) {
            return;
        }

        DropEdited(KIND_DOODAD, chunk->m_doodadDefLinkList);
        DropEdited(KIND_BUILDING, chunk->m_mapObjDefLinkList);

        float x = MAP_ORIGIN - chunk->m_cOffset.y * CHUNK_SIZE;
        float y = MAP_ORIGIN - chunk->m_cOffset.x * CHUNK_SIZE;

        for (const auto& entry : edits) {
            const Edit& edit = entry.second;

            if (edit.m_hidden) {
                continue;
            }

            CAaBox box = UsableBounds(edit);

            if (box.t.x < x - CHUNK_SIZE || box.b.x > x || box.t.y < y - CHUNK_SIZE || box.b.y > y) {
                continue;
            }

            CMapBaseObj* object = Find(edit.m_kind, edit.m_id);
            object = object ? object : Create(edit);

            if (object) {
                LinkToChunk(edit.m_kind, object, chunk);
            }
        }
    }

    // Whether a building's room holds the box, and whether every such room can take it yet.
    static bool InsideBuilding(const CAaBox& box, bool& ready) {
        bool inside = false;
        ready = true;

        for (CMapObjDef* building = CMap::mapObjDefHash.m_fulllist.Head(); building; building = CMap::mapObjDefHash.m_fulllist.Next(building)) {
            if (WorldEdit::IsGhost(building) || !building->m_bbox.Intersects(box)) {
                continue;
            }

            // Its rooms are not known yet.
            if (!(building->m_flags & MAPOBJ_FLAG_PREPARED)) {
                inside = true;
                ready = false;
                continue;
            }

            // Only the rooms near the viewer load, so the others must not be waited for.
            for (CMapBaseObjLink* link = building->m_mapObjDefGroupLinkList.Head(); link; link = building->m_mapObjDefGroupLinkList.Next(link)) {
                CMapObjDefGroup* room = static_cast<CMapObjDefGroup*>(link->m_owner);

                if (room->m_bbox.Intersects(box)) {
                    inside = true;
                    ready = ready && (room->m_flags & MAPOBJ_FLAG_REFS_CREATED);
                }
            }
        }

        return inside;
    }

    void Tick() {
        std::vector<uint32_t> waiting;

        for (uint32_t id : s_unsettled) {
            CMapDoodadDef* doodad = FindDoodad(id);

            if (!doodad || !FindEdit(KIND_DOODAD, id)) {
                continue;
            }

            bool ready;

            if (!(doodad->m_flags & MAPOBJ_FLAG_PREPARED)) {
                waiting.push_back(id);
            } else if (InsideBuilding(doodad->m_bbox, ready)) {
                if (ready) {
                    // Where it is now, not where its edit has it: it may be in the middle of a drag.
                    KeepDoodad(doodad, doodad->m_mat);
                } else {
                    waiting.push_back(id);
                }
            }
        }

        s_unsettled.swap(waiting);
    }

    bool IsEditable(KIND kind, uint32_t id) {
        return FindEdit(kind, id) || FindFileEntry(kind, id, nullptr);
    }

    bool Describe(KIND kind, uint32_t id, Edit& edit) {
        const Edit* stored = FindEdit(kind, id);

        if (stored) {
            edit = *stored;
        } else {
            edit.m_kind = kind;
            edit.m_id = id;
            edit.m_hidden = false;

            if (!FindFileEntry(kind, id, &edit)) {
                return false;
            }
        }

        CMapBaseObj* object = Find(kind, id);

        if (object) {
            edit.m_bounds = kind == KIND_DOODAD ? static_cast<CMapDoodadDef*>(object)->m_bbox : static_cast<CMapObjDef*>(object)->m_bbox;
        }

        return true;
    }
}

#endif
