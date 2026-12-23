#include "WorldEdit.h"

#if defined(WOWDECOMP_WORLD_EDIT)

#include "WorldEdit_Preview.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "Engine/Source/Base/CDataStore.h"
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/lua-5.1/src/lauxlib.h"
#include "Engine/Source/lua-5.1/src/lua.h"
#include "WoW/Source/Client.h"
#include "WoW/Source/Object/ObjectClient/Object_C.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapBaseObj.h"
#include "WoW/Source/WowSvcs/WowSvcsClient/ClientServices.h"

#if defined(WOWDECOMP_DEV_REMOTE)
#include <windows.h>
#include "WoW/Source/DevStreamArchives.h"
#endif

// Lua side of the world editor. Positions are world yards and angles radians. Every change comes back through one
// global function, WorldEdit_OnEvent(event, ...), when Lua has defined it:
//   "SELECTED"                                             read it with WorldEdit_GetSelection()
//   "CHANGED", before (7 numbers), after (7 numbers)       the player let go of a handle; each is x, y, z, yaw, pitch,
//                                                          roll, scale of the selected object
//   "PLACE", x, y, z, yaw                                  a click on the ground while placing; yaw faces the camera
namespace WorldEdit {
    static const char* const TARGET_NAMES[] = { nullptr, "gameobject", "creature", "doodad", "building" };
    static const char* const TOOL_NAMES[] = { "select", "move", "rotate", "scale" };

    static bool s_allowed; // by the server, for this UI

    template <class Push>
    static void Send(const char* event, Push push) {
        lua_State* L = FrameScript_GetContext();

        if (!L) {
            return;
        }

        // Lua made by an addon has to run as such, or it could do what only the game's own Lua may.
        const char* taint = lua_tainted;

        if (++lua_taintexpected && !lua_taintedclosure) {
            lua_tainted = nullptr;
        }

        int32_t top = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, FrameScript_GetErrorHandlerReference());
        lua_pushstring(L, "WorldEdit_OnEvent");
        lua_rawget(L, LUA_GLOBALSINDEX);

        if (lua_isfunction(L, -1)) {
            lua_pushstring(L, event);
            int32_t arguments = 1 + push(L);
            lua_pcall(L, arguments, 0, top + 1);
        }

        lua_settop(L, top);

        if (lua_taintexpected && !lua_taintedclosure) {
            lua_tainted = taint;
        }

        if (--lua_taintexpected <= 0) {
            lua_taintexpected = 0;
        }
    }

    static int32_t PushPlacement(lua_State* L, const MapEdits::Placement& placement) {
        lua_pushnumber(L, placement.m_position.x);
        lua_pushnumber(L, placement.m_position.y);
        lua_pushnumber(L, placement.m_position.z);
        lua_pushnumber(L, placement.m_yaw);
        lua_pushnumber(L, placement.m_pitch);
        lua_pushnumber(L, placement.m_roll);
        lua_pushnumber(L, placement.m_scale);
        return 7;
    }

    void SendSelected() {
        Send("SELECTED", [](lua_State*) { return 0; });
    }

    void SendChanged(const Selection&, const MapEdits::Placement& before, const MapEdits::Placement& after) {
        Send("CHANGED", [&](lua_State* L) {
            int32_t count = PushPlacement(L, before);
            return count + PushPlacement(L, after);
        });
    }

    void SendPlace(const C3Vector& point, float yaw) {
        Send("PLACE", [&](lua_State* L) {
            lua_pushnumber(L, point.x);
            lua_pushnumber(L, point.y);
            lua_pushnumber(L, point.z);
            lua_pushnumber(L, yaw);
            return 4;
        });
    }

    static MapEdits::Placement ReadPlacement(lua_State* L, int32_t first) {
        MapEdits::Placement placement;
        placement.m_position.x = static_cast<float>(luaL_checknumber(L, first));
        placement.m_position.y = static_cast<float>(luaL_checknumber(L, first + 1));
        placement.m_position.z = static_cast<float>(luaL_checknumber(L, first + 2));
        placement.m_yaw = static_cast<float>(luaL_checknumber(L, first + 3));
        placement.m_pitch = static_cast<float>(luaL_optnumber(L, first + 4, 0.0));
        placement.m_roll = static_cast<float>(luaL_optnumber(L, first + 5, 0.0));
        placement.m_scale = static_cast<float>(luaL_optnumber(L, first + 6, 1.0));
        return placement;
    }

    static MapEdits::KIND ReadKind(lua_State* L, int32_t index) {
        const char* name = luaL_checkstring(L, index);

        if (!strcmp(name, "doodad")) {
            return MapEdits::KIND_DOODAD;
        }

        if (!strcmp(name, "building")) {
            return MapEdits::KIND_BUILDING;
        }

        luaL_error(L, "kind must be \"doodad\" or \"building\", not \"%s\"", name);
        return MapEdits::KIND_NONE;
    }

    // WorldEdit_SetEnabled(on): turning it on does nothing until the server allows it.
    static int32_t Script_SetEnabled(lua_State* L) {
        SetEnabled(s_allowed && lua_toboolean(L, 1) != 0);
        return 0;
    }

    // WorldEdit_SetTool("select" | "move" | "rotate" | "scale")
    static int32_t Script_SetTool(lua_State* L) {
        const char* name = luaL_checkstring(L, 1);

        for (int32_t i = 0; i < 4; i++) {
            if (!strcmp(name, TOOL_NAMES[i])) {
                s_tool = static_cast<TOOL>(i);
                return 0;
            }
        }

        return luaL_error(L, "unknown tool \"%s\"", name);
    }

    // WorldEdit_SetObjectSpace(on): handles follow the object's own turn instead of the world's axes.
    static int32_t Script_SetObjectSpace(lua_State* L) {
        s_objectSpace = lua_toboolean(L, 1) != 0;
        return 0;
    }

    static double NumberOr(lua_State* L, int32_t index, double other) {
        return lua_isnumber(L, index) ? lua_tonumber(L, index) : other;
    }

    // WorldEdit_SetPlacing(on[, kind, model[, scale[, extra[, level]]]]): what is placed shows under the mouse.
    // "doodad" and "building": model is a file. "gameobject": a GameObjectDisplayInfo id; scale and extra are the size and
    // type of its template. "creature": a CreatureDisplayInfo id; scale, extra and level are the scale, family and lowest
    // level of its template. A mark shows instead when there is no such model, which is no error. Only a building that
    // cannot be loaded is not placed at all: it returns false then, else nothing.
    static int32_t Script_SetPlacing(lua_State* L) {
        s_placing = lua_toboolean(L, 1) != 0;
        ClearGhost();

        if (!s_placing || !s_enabled || !lua_isstring(L, 2) || !lua_isstring(L, 3)) {
            return 0;
        }

        const char* kind = lua_tostring(L, 2);
        uint32_t displayId = static_cast<uint32_t>(NumberOr(L, 3, 0.0));
        float scale = static_cast<float>(NumberOr(L, 4, 1.0));
        int32_t extra = static_cast<int32_t>(NumberOr(L, 5, 0.0));
        int32_t level = static_cast<int32_t>(NumberOr(L, 6, 0.0));

        if (!strcmp(kind, TARGET_NAMES[TARGET_DOODAD])) {
            SetGhostModel(TARGET_DOODAD, lua_tostring(L, 3));
        } else if (!strcmp(kind, TARGET_NAMES[TARGET_BUILDING])) {
            if (!SetGhostModel(TARGET_BUILDING, lua_tostring(L, 3))) {
                s_placing = false;
                lua_pushboolean(L, 0);
                return 1;
            }
        } else if (!strcmp(kind, TARGET_NAMES[TARGET_GAMEOBJECT])) {
            SetGhostObject(displayId, scale, static_cast<uint32_t>(extra));
        } else if (!strcmp(kind, TARGET_NAMES[TARGET_CREATURE])) {
            SetGhostCreature(displayId, scale, extra, level);
        }

        return 0;
    }

    // kind, id, entry, name, x, y, z, yaw, pitch, roll, scale = WorldEdit_GetSelection()
    // id: the low part of a game object's or NPC's guid, or a map object's unique id. name: the model file of a map
    // object. Nothing when nothing is selected or it is gone.
    static int32_t Script_GetSelection(lua_State* L) {
        MapEdits::Placement placement;

        if (s_selection.m_target == TARGET_NONE || !GetPlacement(s_selection, placement)) {
            return 0;
        }

        lua_pushstring(L, TARGET_NAMES[s_selection.m_target]);

        if (MapKind(s_selection.m_target) != MapEdits::KIND_NONE) {
            MapEdits::Edit edit;
            MapEdits::Describe(MapKind(s_selection.m_target), s_selection.m_id, edit);
            lua_pushnumber(L, s_selection.m_id);
            lua_pushnumber(L, 0);
            lua_pushstring(L, edit.m_file.c_str());
        } else {
            CGObject_C* object = ClntObjMgrObjectPtr(s_selection.m_guid, TYPE_OBJECT, __FILE__, __LINE__);
            const char* name = object ? object->GetObjectName() : nullptr;
            lua_pushnumber(L, static_cast<double>(s_selection.m_guid.m_guid & 0xFFFFFF));
            lua_pushnumber(L, s_selection.m_guid.GetEntry());
            lua_pushstring(L, name ? name : "");
        }

        return 4 + PushPlacement(L, placement);
    }

    // The server makes ids of these types; WOWGUID_TYPE_ holds only the part that tells them apart.
    static WOWGUID LoadedGuid(TARGET target, uint64_t entry, uint32_t id) {
        static const uint64_t SERVER_BITS = 0x0100000000000000ull;
        uint64_t rest = SERVER_BITS | (entry << 24) | (id & 0xFFFFFF);
        WOWGUID guid;
        guid.m_guid = rest | (target == TARGET_GAMEOBJECT ? WOWGUID_TYPE_GAMEOBJECT : WOWGUID_TYPE_CREATURE);

        // An NPC that can be ridden is of the vehicle type.
        if (target == TARGET_CREATURE && !ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__)) {
            guid.m_guid = rest | WOWGUID_TYPE_VEHICLE;
        }

        return guid;
    }

    // WorldEdit_Select(kind, id[, entry]); without arguments it clears the selection. True when the object is loaded.
    static int32_t Script_Select(lua_State* L) {
        Selection selection = { TARGET_NONE, WOWGUID(), 0 };

        if (lua_isstring(L, 1)) {
            const char* kind = lua_tostring(L, 1);
            uint32_t id = static_cast<uint32_t>(luaL_checknumber(L, 2));
            uint64_t entry = static_cast<uint64_t>(luaL_optnumber(L, 3, 0.0));

            for (int32_t i = TARGET_GAMEOBJECT; i <= TARGET_BUILDING; i++) {
                if (!strcmp(kind, TARGET_NAMES[i])) {
                    selection.m_target = static_cast<TARGET>(i);
                }
            }

            if (MapKind(selection.m_target) != MapEdits::KIND_NONE) {
                selection.m_id = id;
            } else {
                selection.m_guid = LoadedGuid(selection.m_target, entry, id);
            }

            MapEdits::Placement placement;

            if (!GetPlacement(selection, placement)) {
                lua_pushboolean(L, 0);
                return 1;
            }
        }

        Select(selection);
        lua_pushboolean(L, 1);
        return 1;
    }

    // WorldEdit_SetTransform(x, y, z, yaw, pitch, roll, scale): moves the selected object on this client only, once the
    // server has allowed editing.
    static int32_t Script_SetTransform(lua_State* L) {
        lua_pushboolean(L, s_allowed && SetPlacement(s_selection, ReadPlacement(L, 1)));
        return 1;
    }

    // x, y, z = WorldEdit_GetMousePoint(): the ground under the mouse.
    static int32_t Script_GetMousePoint(lua_State* L) {
        C3Vector point;

        if (!GroundUnderMouse(point)) {
            return 0;
        }

        lua_pushnumber(L, point.x);
        lua_pushnumber(L, point.y);
        lua_pushnumber(L, point.z);
        return 3;
    }

    // mapId, editable = WorldEdit_GetMap(): a dungeon that is one building has no map objects to edit.
    static int32_t Script_GetMap(lua_State* L) {
        lua_pushnumber(L, s_mapId);
        lua_pushboolean(L, !CMap::bDungeon);
        return 2;
    }

    // file, hidden, x, y, z, yaw, pitch, roll, scale, minX, minY, minZ, maxX, maxY, maxZ, doodadSet, nameSet,
    // loaded = WorldEdit_GetMapObject(kind, id). The box is the object's own once its model has loaded.
    static int32_t Script_GetMapObject(lua_State* L) {
        MapEdits::Edit edit;
        MapEdits::KIND kind = ReadKind(L, 1);
        uint32_t id = static_cast<uint32_t>(luaL_checknumber(L, 2));

        if (!MapEdits::Describe(kind, id, edit)) {
            return 0;
        }

        lua_pushstring(L, edit.m_file.c_str());
        lua_pushboolean(L, edit.m_hidden);
        int32_t count = 2 + PushPlacement(L, edit.m_placement);
        lua_pushnumber(L, edit.m_bounds.b.x);
        lua_pushnumber(L, edit.m_bounds.b.y);
        lua_pushnumber(L, edit.m_bounds.b.z);
        lua_pushnumber(L, edit.m_bounds.t.x);
        lua_pushnumber(L, edit.m_bounds.t.y);
        lua_pushnumber(L, edit.m_bounds.t.z);
        lua_pushnumber(L, edit.m_doodadSet);
        lua_pushnumber(L, edit.m_nameSet);
        CMapBaseObj* object = MapEdits::Find(kind, id);
        lua_pushboolean(L, object && (object->m_flags & MAPOBJ_FLAG_PREPARED));
        return count + 9;
    }

    static std::string Lower(const char* text) {
        std::string out = text;

        for (char& c : out) {
            c = c == '/' ? '\\' : static_cast<char>(tolower(static_cast<unsigned char>(c)));
        }

        return out;
    }

    static bool EndsWith(const std::string& text, const char* end) {
        size_t length = strlen(end);
        return text.size() >= length && !text.compare(text.size() - length, length, end);
    }

    // House_001.wmo is a room of House.wmo and House_001_lod1.wmo a simpler copy of it: neither can be placed alone.
    static bool IsRoomFile(const std::string& name) {
        size_t end = name.size() - 4; // without .wmo

        if (end > 5 && !name.compare(end - 5, 4, "_lod") && isdigit(static_cast<unsigned char>(name[end - 1]))) {
            end -= 5;
        }

        return end > 4 && name[end - 4] == '_' && isdigit(static_cast<unsigned char>(name[end - 3])) && isdigit(static_cast<unsigned char>(name[end - 2])) && isdigit(static_cast<unsigned char>(name[end - 1]));
    }

    static int32_t AddModel(const char* fileName, void* param) {
        std::string name = Lower(fileName);

        if (EndsWith(name, ".mdx") || EndsWith(name, ".mdl")) {
            name.replace(name.size() - 3, 3, "m2");
        }

        if (EndsWith(name, ".m2") || (EndsWith(name, ".wmo") && !IsRoomFile(name))) {
            static_cast<std::vector<std::string>*>(param)->push_back(name);
        }

        return 1;
    }

#if defined(WOWDECOMP_DEV_REMOTE)
    static void AddFolder(const std::string& root, const std::string& folder, std::vector<std::string>& models) {
        WIN32_FIND_DATAA entry;
        HANDLE find = FindFirstFileA((root + folder + "*").c_str(), &entry);

        if (find == INVALID_HANDLE_VALUE) {
            return;
        }

        do {
            if (!(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                AddModel((folder + entry.cFileName).c_str(), &models);
            } else if (entry.cFileName[0] != '.') {
                AddFolder(root, folder + entry.cFileName + "\\", models);
            }
        } while (FindNextFileA(find, &entry));

        FindClose(find);
    }
#endif

    // Every model of the client's archives, read once: the first search takes a moment.
    static const std::vector<std::string>& Models() {
        static std::vector<std::string> s_models;

        if (s_models.empty()) {
            ClientListArchiveFiles(AddModel, &s_models);
#if defined(WOWDECOMP_DEV_REMOTE)
            for (const DevStreamFolder& folder : DevStreamListFolders()) {
                // Only the folders placeable models live in; creatures and items hold thousands that are not.
                for (const char* part : { "World\\", "Dungeons\\", "Buildings\\" }) {
                    AddFolder(folder.root, part, s_models);
                }
            }
#endif
            std::sort(s_models.begin(), s_models.end());
            s_models.erase(std::unique(s_models.begin(), s_models.end()), s_models.end());
        }

        return s_models;
    }

    // table, total = WorldEdit_FindModels(text[, limit]): model files whose path holds every word of text.
    static int32_t Script_FindModels(lua_State* L) {
        std::string text = Lower(luaL_checkstring(L, 1));
        int32_t limit = static_cast<int32_t>(luaL_optnumber(L, 2, 200.0));
        std::vector<std::string> words;
        size_t start = 0;

        while (start < text.size()) {
            size_t end = std::min(text.find(' ', start), text.size());

            if (end > start) {
                words.push_back(text.substr(start, end - start));
            }

            start = end + 1;
        }

        lua_newtable(L);
        int32_t found = 0;

        for (const std::string& model : Models()) {
            bool matches = true;

            for (const std::string& word : words) {
                matches = matches && model.find(word) != std::string::npos;
            }

            if (matches && ++found <= limit) {
                lua_pushstring(L, model.c_str());
                lua_rawseti(L, -2, found);
            }
        }

        lua_pushnumber(L, found);
        return 2;
    }

    enum OP : uint8_t {
        OP_BEGIN = 0,  // u32 map: forget its edits, the list follows
        OP_OBJECT = 1, // u32 map, u8 kind, u32 id, u8 hidden, string file, 7 floats placement, 6 floats box, u16 doodad
                       // set, u16 name set
        OP_REMOVE = 2, // u32 map, u8 kind, u32 id: the map file's own object returns
        OP_ALLOW = 3,  // u8 on: this player may use the editor
        OP_NONE = 0xFF,
    };

    static const uint32_t MESSAGE_MAGIC = 0x54494445;

    static bool ReadFloat(CDataStore* msg, float& value) {
        value = 0.0f;
        msg->Get(value);
        return std::isfinite(value);
    }

    static bool ReadVector(CDataStore* msg, C3Vector& value) {
        return ReadFloat(msg, value.x) && ReadFloat(msg, value.y) && ReadFloat(msg, value.z);
    }

    // CDataStore moves its read position past the end when a read did not fit.
    static bool IsWhole(const CDataStore* msg) {
        return msg->m_read <= msg->m_size;
    }

    // One step of the server's list of edits. There is no Lua function for this: with one, any player could take a
    // building out of the way with /run.
    static int32_t Packet_SMSG_DUMP_OBJECTS_DATA(void*, NETMESSAGE, uint32_t, CDataStore* msg) {
        uint32_t magic = 0;
        uint8_t op = OP_NONE;
        msg->Get(magic).Get(op);

        if (magic != MESSAGE_MAGIC) {
            return 1;
        }

        if (op == OP_ALLOW) {
            uint8_t on = 0;
            msg->Get(on);

            if (IsWhole(msg)) {
                s_allowed = on != 0;

                if (!s_allowed) {
                    SetEnabled(false);
                }
            }

            return 1;
        }

        uint32_t mapId = 0;
        msg->Get(mapId);

        if (op == OP_BEGIN) {
            if (IsWhole(msg)) {
                MapEdits::Clear(static_cast<int32_t>(mapId));
            }

            return 1;
        }

        uint8_t kind = MapEdits::KIND_NONE;
        MapEdits::Edit edit;
        edit.m_id = 0;
        msg->Get(kind).Get(edit.m_id);

        if (!IsWhole(msg) || (kind != MapEdits::KIND_DOODAD && kind != MapEdits::KIND_BUILDING)) {
            return 1;
        }

        edit.m_kind = static_cast<MapEdits::KIND>(kind);

        if (op == OP_REMOVE) {
            MapEdits::Remove(static_cast<int32_t>(mapId), edit.m_kind, edit.m_id);
            return 1;
        }

        if (op != OP_OBJECT) {
            return 1;
        }

        uint8_t hidden = 0;
        char file[260];
        msg->Get(hidden).GetString(file, sizeof(file));
        MapEdits::Placement& placement = edit.m_placement;

        if (!IsWhole(msg) || !ReadVector(msg, placement.m_position) || !ReadFloat(msg, placement.m_yaw) || !ReadFloat(msg, placement.m_pitch) || !ReadFloat(msg, placement.m_roll) || !ReadFloat(msg, placement.m_scale) || !ReadVector(msg, edit.m_bounds.b) || !ReadVector(msg, edit.m_bounds.t)) {
            return 1;
        }

        edit.m_doodadSet = 0;
        edit.m_nameSet = 0;
        msg->Get(edit.m_doodadSet).Get(edit.m_nameSet);
        edit.m_file = file;
        edit.m_hidden = hidden != 0;

        // A model this client lacks would come up as the error cube or not at all.
        if (IsWhole(msg) && (edit.m_hidden || SFile::FileExists(file))) {
            MapEdits::Set(static_cast<int32_t>(mapId), edit);
        }

        return 1;
    }

    void Register() {
        // Lua was made anew, by a login or a reload of the UI; whatever was being edited has no window any more.
        SetEnabled(false);
        s_allowed = false;
        s_tool = TOOL_MOVE;
        s_objectSpace = false;
        ClientServices::SetMessageHandler(SMSG_DUMP_OBJECTS_DATA, Packet_SMSG_DUMP_OBJECTS_DATA, nullptr);
        FrameScript_RegisterFunction("WorldEdit_SetEnabled", Script_SetEnabled);
        FrameScript_RegisterFunction("WorldEdit_SetTool", Script_SetTool);
        FrameScript_RegisterFunction("WorldEdit_SetObjectSpace", Script_SetObjectSpace);
        FrameScript_RegisterFunction("WorldEdit_SetPlacing", Script_SetPlacing);
        FrameScript_RegisterFunction("WorldEdit_GetSelection", Script_GetSelection);
        FrameScript_RegisterFunction("WorldEdit_Select", Script_Select);
        FrameScript_RegisterFunction("WorldEdit_SetTransform", Script_SetTransform);
        FrameScript_RegisterFunction("WorldEdit_GetMousePoint", Script_GetMousePoint);
        FrameScript_RegisterFunction("WorldEdit_GetMap", Script_GetMap);
        FrameScript_RegisterFunction("WorldEdit_GetMapObject", Script_GetMapObject);
        FrameScript_RegisterFunction("WorldEdit_FindModels", Script_FindModels);
        RegisterPreview();
    }
}

#endif
