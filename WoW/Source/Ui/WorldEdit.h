#ifndef WOW_SOURCE_UI_WORLDEDIT_H
#define WOW_SOURCE_UI_WORLDEDIT_H

// Not in the original; built with WOWDECOMP_WORLD_EDIT. The game client as its own editor: while edit mode is on, a
// click in the world selects a game object, an NPC, or a prop or building of the map, and handles drawn on it move,
// turn or scale it. The client only shows the change and reports it to Lua (WorldEdit_OnEvent); the server decides,
// stores it and tells every player. Lua API: WorldEdit_Scripts.cpp. Map objects: WoW/Source/WorldClient/MapEdits.h.

#if defined(WOWDECOMP_WORLD_EDIT)

#include <cstdint>
#include "WoW/Source/Object/WGUID.h"
#include "WoW/Source/WorldClient/MapEdits.h"

class CGWorldFrame;
class CMapObjDef;
class CMouseEvent;

namespace WorldEdit {
    enum TARGET : int32_t {
        TARGET_NONE = 0,
        TARGET_GAMEOBJECT = 1,
        TARGET_CREATURE = 2,
        TARGET_DOODAD = 3,
        TARGET_BUILDING = 4,
    };

    enum TOOL : int32_t {
        TOOL_SELECT = 0,
        TOOL_MOVE = 1,
        TOOL_ROTATE = 2,
        TOOL_SCALE = 3,
    };

    // Held by id and looked up each time: the object can unload, or be made anew by the server, between two frames.
    struct Selection {
        TARGET m_target;
        WOWGUID m_guid;  // game objects and creatures
        uint32_t m_id;   // doodads and buildings
    };

    struct Ray {
        C3Vector m_start;
        C3Vector m_direction;
        float m_length;
    };

    // State shared by the parts.
    extern bool s_enabled;
    extern bool s_placing;
    extern bool s_objectSpace;
    extern TOOL s_tool;
    extern Selection s_selection;

    // WorldEdit.cpp, called by CGWorldFrame.
    void Render(CGWorldFrame* frame);
    bool MouseDown(CGWorldFrame* frame, const CMouseEvent& evt);
    bool MouseUp(CGWorldFrame* frame, const CMouseEvent& evt);
    void SetEnabled(bool enabled);
    void Select(const Selection& selection);
    bool GroundUnderMouse(C3Vector& point);

    // WorldEdit_Target.cpp
    MapEdits::KIND MapKind(TARGET target);
    bool GetPlacement(const Selection& selection, MapEdits::Placement& placement);
    bool SetPlacement(const Selection& selection, const MapEdits::Placement& placement);
    bool GetBox(const Selection& selection, CAaBox& box, C44Matrix& matrix);
    // Creatures and game objects that are buildings only turn around the vertical axis.
    bool TurnsFreely(const Selection& selection);
    Selection Pick(const Ray& ray, const C3Vector& camera);
    // Where the ray meets terrain or a building other than ignored.
    bool IntersectGround(const Ray& ray, const Selection* ignored, C3Vector& point);

    // WorldEdit_Gizmo.cpp
    void DrawGizmo(const Ray& mouse, const C3Vector& camera);
    void DrawSelectionBox();
    void DrawPlacingMark(const C3Vector& point);
    // Takes hold of the handle under the mouse. False when there is none.
    bool BeginDrag(const Ray& mouse, const C3Vector& camera);
    void UpdateDrag(const Ray& mouse, bool snap);
    // Ends the drag; true when the object ended up somewhere else.
    bool EndDrag(MapEdits::Placement& before, MapEdits::Placement& after);
    void CancelDrag();
    bool IsDragging();

    // WorldEdit_Ghost.cpp: what is about to be placed, shown under the mouse. One at a time; each Set replaces the last,
    // and leaves none when there is no such model. SetGhostModel then returns false.
    bool SetGhostModel(TARGET kind, const char* file);
    void SetGhostObject(uint32_t displayId, float scale, uint32_t type);
    void SetGhostCreature(uint32_t displayId, float scale, int32_t family, int32_t level);
    // Once a frame. False while there is nothing of it to see.
    bool ShowGhost(const C3Vector& point, float yaw);
    void HideGhost();
    void ClearGhost();
    // The world has to leave the building that is only shown out of what is inside what.
    bool IsGhost(const CMapObjDef* building);

    // WorldEdit_Scripts.cpp
    void Register();
    void SendSelected();
    void SendChanged(const Selection& selection, const MapEdits::Placement& before, const MapEdits::Placement& after);
    void SendPlace(const C3Vector& point, float yaw);
}

#endif

#endif
