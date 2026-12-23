#ifndef WOW_SOURCE_WORLDCLIENT_MAPEDITS_H
#define WOW_SOURCE_WORLDCLIENT_MAPEDITS_H

// Not in the original; built with WOWDECOMP_WORLD_EDIT. Edits on top of the map files: a doodad (M2) or building (WMO)
// of an ADT that was moved, turned, scaled or hidden, or one that was added. The server keeps the list and sends it to
// every client (WoW/Source/Ui/WorldEdit_Scripts.cpp), which applies it to what is loaded and to every chunk that loads
// later, so no map file or patch changes. Terrain, the server's collision and dungeons that are one WMO are not covered.

#if defined(WOWDECOMP_WORLD_EDIT)

#include <cstdint>
#include <string>
#include "Engine/Source/Tempest/C3Vector.h"
#include "Engine/Source/Tempest/C44Matrix.h"
#include "Engine/Source/Tempest/CAaBox.h"

class CMapBaseObj;
class CMapChunk;
class CMapObjDef;

namespace MapEdits {
    enum KIND : int32_t {
        KIND_NONE = 0,
        KIND_DOODAD = 1,
        KIND_BUILDING = 2,
    };

    // Position in world coordinates; angles in radians, applied yaw (z), pitch (y), roll (x), as the server's
    // `.gobject turn` does.
    struct Placement {
        C3Vector m_position;
        float m_yaw;
        float m_pitch;
        float m_roll;
        float m_scale; // doodads only, 1 for buildings
    };

    struct Edit {
        KIND m_kind;
        uint32_t m_id; // the ADT's unique id, or one from the server for an added object
        std::string m_file;
        Placement m_placement;
        CAaBox m_bounds; // world box, decides which chunks hold the object
        uint16_t m_doodadSet;
        uint16_t m_nameSet;
        bool m_hidden;
    };

    C44Matrix BuildMatrix(const Placement& placement);
    // Yaw, pitch and roll of a matrix's rotation; position and scale of placement stay.
    void SetAngles(Placement& placement, const C44Matrix& matrix);

    // The list, per map. Set and Remove change the loaded world at once when mapId is the current map.
    void Set(int32_t mapId, const Edit& edit);
    void Remove(int32_t mapId, KIND kind, uint32_t id);
    void Clear(int32_t mapId);
    uint32_t Count(int32_t mapId);

    // Whether a building's file and those of its rooms are all there. The client closes when it reads one that is not, so
    // an edit with such a building is not shown.
    bool HasBuildingFiles(const char* file);

    // Called by CMapChunk once its doodad and building references exist.
    void OnChunkRefs(CMapChunk* chunk);
    // Once a frame, before the world updates.
    void Tick();

    // An object of the current map as it is now: its edit, else its ADT entry. False when neither is loaded.
    bool Describe(KIND kind, uint32_t id, Edit& edit);
    // Moves the loaded object without touching the list, for a drag in progress. False when it is not loaded or nothing
    // loaded would hold it there; it then stays where it was.
    bool Preview(KIND kind, uint32_t id, const Placement& placement);
    // The model's own box and the matrix that puts it in the world.
    bool GetBox(KIND kind, uint32_t id, CAaBox& box, C44Matrix& matrix);
    CMapBaseObj* Find(KIND kind, uint32_t id);

    // Nearest doodad or building between start and end, closer than distance (0..1 of the way, updated). viewStart and
    // viewEnd are the same points in view space. The current view must be the world camera's.
    bool Pick(const C3Vector& start, const C3Vector& end, const C3Vector& viewStart, const C3Vector& viewEnd, float& distance, KIND& kind, uint32_t& id);
    // Nearest building of any kind, also those of game objects.
    CMapObjDef* PickBuilding(const C3Vector& start, const C3Vector& end, float& distance);
    bool IsEditable(KIND kind, uint32_t id);
}

#endif

#endif
