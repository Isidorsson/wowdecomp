#include "DevStreamReload.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/ConsoleBase/IConsole.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/Storm/H/storm.h"
#include "WoW/Source/DB/DBClient/DBClient.h"
#include "WoW/Source/DevStreamPath.h"
#include "WoW/Source/Glue/CGlueMgr.h"
#include "WoW/Source/Object/ObjectClient/GameObject_C.h"
#include "WoW/Source/Object/ObjectClient/Player_C.h"
#include "WoW/Source/Object/ObjectClient/Unit_C.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/UIUtil/PortraitButton.h"
#include "WoW/Source/WorldClient/CDetailDoodadData.h"
#include "WoW/Source/WorldClient/DetailDoodad.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapDoodadDef.h"
#include "WoW/Source/WorldClient/World.h"

// Engine/Source/Services/Texture.cpp and Engine/Source/Model2/M2Cache.cpp, which WarcraftXL's reload calls too.
uint32_t WarcraftXLReloadTextures(const char* name, uint32_t* busy, uint32_t* atlas);
uint32_t WarcraftXLEvictModels(const char* leaf, void** out, uint32_t capacity);
// Engine/Source/SoundEngine/SoundEngine.cpp.
uint32_t WarcraftXLDropCachedSounds(const char* filename, uint32_t* cached);

// What CM2Scene::CreateModel draws when a model file is missing (Spells\ErrorCube.mdx), as ModelLeaf names it.
static const char* const PLACEHOLDER_LEAF = "errorcube.m2";

// The most model files of one name dropped at once.
static const uint32_t EVICT_MAX = 64;

// How deep a model's attachments (weapons, a rider, a mount) are followed.
static const int32_t ATTACH_DEPTH = 3;

static const uint32_t WDT_MAIN = 'MAIN';
static const uint32_t IFF_HEADER_SIZE = 2 * sizeof(uint32_t);

static std::string WithoutExtension(const std::string& name) {
    std::string extension = DevStreamExtension(name);
    return extension.empty() ? name : name.substr(0, name.size() - extension.size() - 1);
}

uint32_t DevStreamReloadTexture(const std::string& name, uint32_t& busy, uint32_t& atlas) {
    return WarcraftXLReloadTextures(WithoutExtension(name).c_str(), &busy, &atlas);
}

uint32_t DevStreamDropSound(const std::string& name, uint32_t& cached) {
    return WarcraftXLDropCachedSounds(name.c_str(), &cached);
}

static bool IsDigit(char c) {
    return isdigit(static_cast<unsigned char>(c)) != 0;
}

// How many characters end a model's sidecar file name after the model's own: "00" of a skin, "0060-00" of an
// animation file (CM2Shared's MakeAnimFileName). 0 when the stem does not end that way.
static size_t SidecarSuffix(const std::string& stem, const std::string& extension) {
    size_t n = stem.size();

    if (extension == "skin") {
        return n >= 2 && IsDigit(stem[n - 1]) && IsDigit(stem[n - 2]) ? 2 : 0;
    }

    if (extension == "anim") {
        bool shaped = n >= 7 && stem[n - 3] == '-';

        for (size_t i : { n - 7, n - 6, n - 5, n - 4, n - 2, n - 1 }) {
            shaped = shaped && IsDigit(stem[i]);
        }

        return shaped ? 7 : 0;
    }

    return 0;
}

// The cache keeps a model by its file name alone, with .m2; a skin "Foo00.skin" and an animation file
// "Foo0060-00.anim" belong to "Foo.m2".
static std::string ModelLeaf(const std::string& name) {
    size_t slash = name.find_last_of("\\/");
    std::string leaf = DevStreamLower(slash == std::string::npos ? name : name.substr(slash + 1));
    std::string extension = DevStreamExtension(leaf);
    std::string stem = WithoutExtension(leaf);

    if (extension == "skin" || extension == "anim") {
        size_t suffix = SidecarSuffix(stem, extension);

        if (!suffix) {
            return "";
        }

        stem.resize(stem.size() - suffix);
    }

    return stem + ".m2";
}

uint32_t DevStreamEvictModel(const std::string& name, std::vector<const void*>& evicted) {
    std::string leaf = ModelLeaf(name);

    if (leaf.empty()) {
        return 0;
    }

    void* files[EVICT_MAX];
    uint32_t count = WarcraftXLEvictModels(leaf.c_str(), files, EVICT_MAX);
    evicted.insert(evicted.end(), files, files + (std::min)(count, EVICT_MAX));
    return count;
}

bool DevStreamIsModelName(const std::string& name) {
    return !ModelLeaf(name).empty();
}

static bool DrawsWith(const CM2Model* model, const std::vector<const void*>& evicted, int32_t depth) {
    if (!model || depth > ATTACH_DEPTH) {
        return false;
    }

    if (std::find(evicted.begin(), evicted.end(), model->m_shared) != evicted.end()) {
        return true;
    }

    for (const CM2Model* child = model->m_attachList; child; child = child->m_attachNext) {
        if (DrawsWith(child, evicted, depth + 1)) {
            return true;
        }
    }

    return false;
}

static bool IsPlaceholder(const CM2Model* model) {
    return model && model->m_shared && ModelLeaf(model->m_shared->m_fileName) == PLACEHOLDER_LEAF;
}

// Whether something attached to the model (a weapon, a helm, shoulders, an aura's model) draws the missing-model
// placeholder. The model itself is left out: a body drawn as the placeholder is matched by its display's file name.
static bool AttachmentDrawsPlaceholder(const CM2Model* model, int32_t depth) {
    if (!model || depth > ATTACH_DEPTH) {
        return false;
    }

    if (depth > 0 && IsPlaceholder(model)) {
        return true;
    }

    for (const CM2Model* child = model->m_attachList; child; child = child->m_attachNext) {
        if (AttachmentDrawsPlaceholder(child, depth + 1)) {
            return true;
        }
    }

    return false;
}

static int32_t CollectGuid(WOWGUID guid, void* param) {
    static_cast<std::vector<WOWGUID>*>(param)->push_back(guid);
    return 1;
}

// A game object's model made again from its file, as CGObject_C::AddWorldObject makes it.
static bool RemakeModel(CGObject_C* object) {
    const char* fileName = nullptr;

    if (!object->GetModelFileName(&fileName) || !fileName) {
        return false;
    }

    std::string extension = DevStreamExtension(fileName);

    if (extension != "m2" && extension != "mdx" && extension != "mdl") {
        return false;
    }

    CM2Model* model = World::s_m2Scene->CreateModel(fileName, 0);

    if (!model) {
        return false;
    }

    object->SetModelFinish(object->SetModelStart(model));
    model->Release();
    return true;
}

using Leaves = std::set<std::string>;

static Leaves LeavesOf(const std::vector<std::string>& names) {
    Leaves leaves;

    for (const std::string& name : names) {
        std::string leaf = ModelLeaf(name);

        if (!leaf.empty()) {
            leaves.insert(leaf);
        }
    }

    return leaves;
}

static bool IsAdded(const char* fileName, const Leaves& added) {
    return fileName && !added.empty() && added.count(ModelLeaf(fileName));
}

static bool ModelIsAdded(CGObject_C* object, const Leaves& added) {
    const char* fileName = nullptr;
    return object->GetModelFileName(&fileName) && IsAdded(fileName, added);
}

static const char* MountModelName(const CGUnit_C* unit) {
    CreatureDisplayInfoRec* displayInfo = g_creatureDisplayInfoDB.GetRecord(unit->m_mountDisplayId);
    CreatureModelDataRec* modelData = displayInfo ? g_creatureModelDataDB.GetRecord(displayInfo->m_modelID) : nullptr;
    return modelData ? modelData->m_modelName : nullptr;
}

// A mount that can be taken down and put up again as the client itself does: its display still resolves to a model,
// and no dismount or mount transition is under way (the server may already have removed it).
static bool MountCanBeRemade(const CGUnit_C* unit) {
    bool dismounting = (unit->m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING) != 0;
    bool current = unit->m_mountDisplayId == static_cast<int32_t>(unit->m_unit->m_unitFieldMountdisplayid);
    return unit->m_mountModel && !dismounting && !unit->m_mountTransitionEffect && current && MountModelName(unit);
}

// The mount is the unit's parent model, so DrawsWith (which walks down from the unit) never reaches it.
static bool MountUses(const CGUnit_C* unit, const DevStreamRedraw& redraw, const Leaves& added) {
    const void* shared = unit->m_mountModel->m_shared;
    bool evicted = std::find(redraw.evicted.begin(), redraw.evicted.end(), shared) != redraw.evicted.end();
    return evicted || IsAdded(MountModelName(unit), added);
}

// A unit made again from its display. On a mount it follows the client's own order (CGUnit_C::PostReenable): mount
// down, body made, mount up, because CreateUnitMount is what scales and poses the rider for the mount.
static bool RedrawUnit(CGUnit_C* unit, const DevStreamRedraw& redraw, const Leaves& added) {
    bool remount = MountCanBeRemade(unit);
    bool mount = remount && MountUses(unit, redraw, added);
    // An attachment that drew the placeholder keeps no name of the file it wanted, so any new model may be it; one
    // still missing comes back as the placeholder again.
    bool body = redraw.everyUnit || DrawsWith(unit->m_worldModel, redraw.evicted, 0) || ModelIsAdded(unit, added) ||
        (!added.empty() && AttachmentDrawsPlaceholder(unit->m_worldModel, 0));

    if (!body && !mount) {
        return false;
    }

    if (remount) {
        unit->DestroyUnitMount(0);
    }

    if (body) {
        unit->UpdateDisplayInfo(1);
    }

    if (remount) {
        unit->CreateUnitMount(0, 0);
    }

    return true;
}

static std::vector<WOWGUID> ObjectsInView() {
    std::vector<WOWGUID> guids;
    ClntObjMgrEnumVisibleObjects(CollectGuid, &guids);
    WOWGUID player = ClntObjMgrGetActivePlayer();

    if (std::none_of(guids.begin(), guids.end(), [&](const WOWGUID& guid) { return guid.m_guid == player.m_guid; })) {
        guids.push_back(player);
    }

    return guids;
}

uint32_t DevStreamRedrawObjects(const DevStreamRedraw& redraw) {
    if (!DevStreamInWorld()) {
        return 0;
    }

    Leaves added = LeavesOf(redraw.added);
    uint32_t redrawn = 0;

    for (const WOWGUID& guid : ObjectsInView()) {
        CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

        if (!object) {
            continue;
        }

        if (object->m_typeId == ID_UNIT || object->m_typeId == ID_PLAYER) {
            redrawn += RedrawUnit(static_cast<CGUnit_C*>(object), redraw, added) ? 1 : 0;
        } else if (object->m_typeId == ID_GAMEOBJECT && (DrawsWith(object->m_worldModel, redraw.evicted, 0) || ModelIsAdded(object, added)) && RemakeModel(object)) {
            redrawn++;
        }
    }

    return redrawn;
}

bool DevStreamPlaceholderDoodads() {
    if (!DevStreamInWorld()) {
        return false;
    }

    // The hash holds every placed doodad; doodadDefList only those still waiting to be prepared.
    for (CMapDoodadDef* doodad = CMap::doodadDefHash.Head(); doodad; doodad = CMap::doodadDefHash.Next(doodad)) {
        const CM2Shared* shared = doodad->m_model ? doodad->m_model->m_shared : nullptr;

        if (shared && ModelLeaf(shared->m_fileName) == PLACEHOLDER_LEAF) {
            return true;
        }
    }

    return false;
}

uint32_t DevStreamDropClutterModels(const std::vector<const void*>& evicted) {
    uint32_t dropped = 0;

    for (uint32_t i = 0; i < CDetailDoodad::s_doodadList.Count() && !evicted.empty(); i++) {
        CDetailDoodadData* data = CDetailDoodad::s_doodadList[i];

        if (!data || !data->m_model || std::find(evicted.begin(), evicted.end(), data->m_model->m_shared) == evicted.end()) {
            continue;
        }

        // The chunks' clutter reads the list's models on every fill: it goes before the first model does.
        if (!dropped) {
            CMap::ClearChunkDetailDoodads();
        }

        data->m_model->Release();
        data->m_model = nullptr;
        dropped++;
    }

    return dropped;
}

void DevStreamRedrawPortraits() {
    if (DevStreamInWorld()) {
        UpdateAllPortraits();
    }
}

void DevStreamReloadInterface() {
    if (DevStreamInWorld()) {
        ConsoleCommandExecute("reloadui", 0);
    } else {
        CGlueMgr::m_reload = 1;
    }
}

bool DevStreamReadAreaInfo(const std::string& name) {
    if (!CMap::bActive || DevStreamPathKey(name) != DevStreamPathKey(CMap::wdtFilename)) {
        return false;
    }

    SFileImpl* file = nullptr;

    if (!SFile::OpenEx(nullptr, CMap::wdtFilename, 0, &file) || !file) {
        return false;
    }

    std::vector<uint8_t> bytes(SFileGetFileSize(file, nullptr));
    bool read = !bytes.empty() && SFileReadFile(file, bytes.data(), static_cast<uint32_t>(bytes.size()), nullptr, nullptr, 0);
    SFileCloseFile(file);

    for (size_t at = 0; read && at + IFF_HEADER_SIZE <= bytes.size();) {
        uint32_t token;
        uint32_t size;
        memcpy(&token, &bytes[at], sizeof(token));
        memcpy(&size, &bytes[at + sizeof(token)], sizeof(size));
        at += IFF_HEADER_SIZE;

        if (token == WDT_MAIN && size == sizeof(CMap::m_areaInfo) && at + size <= bytes.size()) {
            // Only the flags: they say which tiles exist, the rest belongs to the running client.
            for (int32_t i = 0; i < MAP_AREA_COUNT; i++) {
                memcpy(&CMap::m_areaInfo[i].m_flags, &bytes[at + i * sizeof(SMAreaInfo)], sizeof(uint32_t));
            }

            return true;
        }

        at += size;
    }

    return false;
}

bool DevStreamReloadWorld() {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player || !CMap::bActive) {
        return false;
    }

    World::Preload(player->GetPosition(), 0);
    return true;
}

bool DevStreamInWorld() {
    return ClntObjMgrGetActivePlayerObj() != nullptr;
}

#else

uint32_t DevStreamReloadTexture(const std::string& name, uint32_t& busy, uint32_t& atlas) {
    return 0;
}

uint32_t DevStreamDropSound(const std::string& name, uint32_t& cached) {
    cached = 0;
    return 0;
}

bool DevStreamIsModelName(const std::string& name) {
    return false;
}

uint32_t DevStreamEvictModel(const std::string& name, std::vector<const void*>& evicted) {
    return 0;
}

uint32_t DevStreamRedrawObjects(const DevStreamRedraw& redraw) {
    return 0;
}

bool DevStreamPlaceholderDoodads() {
    return false;
}

uint32_t DevStreamDropClutterModels(const std::vector<const void*>& evicted) {
    return 0;
}

void DevStreamRedrawPortraits() {
}

void DevStreamReloadInterface() {
}

bool DevStreamReadAreaInfo(const std::string& name) {
    return false;
}

bool DevStreamReloadWorld() {
    return false;
}

bool DevStreamInWorld() {
    return false;
}

#endif
