// SPDX-License-Identifier: GPL-3.0-or-later

#include "WoW/Source/WorldClient/ModernWmoLoad.h"

#if defined(WOWDECOMP_RETAIL_ASSETS)

#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Storm/H/storm.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapObj.h"
#include "WoW/Source/WorldClient/MapObjGroup.h"
#include "WoW/Source/WorldClient/ModernWmo.h"

#include <cstring>
#include <string>
#include <vector>

static_assert(sizeof(SMOGroupInfo) == 32, "EmptyGroup reads MOGI's 32-byte record");

namespace {

// Where the retail loader reports (SFile2-Core); DebugLog is compiled out of release builds.
constexpr const char* LOG_FILE = "Logs/RetailAssets.log";

// Where CascSource serves a FileDataID (RetailDisplays names models the same way).
constexpr const char* RETAIL_NAME_FORMAT = "retail\\%u.%s";

std::string RetailName(uint32_t fileDataId, const char* extension) {
    char name[64];
    SStrPrintf(name, sizeof(name), RETAIL_NAME_FORMAT, fileDataId, extension);
    return name;
}

bool IsRebuilt(const CMapObj* mapObj) {
    return ModernWmo::IsRebuiltRoot(static_cast<const uint8_t*>(mapObj->m_pWmoData), mapObj->m_wmoFileSize);
}

bool ClientLiquids(const CMapObj* mapObj) {
    return (mapObj->m_header->m_flags & SMOHeader::FLAGS::LIQUID_TYPE_IDS) != 0;
}

std::vector<uint8_t> EmptyGroupFile(const CMapObj* mapObj, uint32_t index) {
    return ModernWmo::EmptyGroup(reinterpret_cast<const uint8_t*>(&mapObj->m_groupInfo[index]), ClientLiquids(mapObj));
}

// The client's SMemAlloc copy of `bytes`, in place of `buffer` (freed).
void* Replace(void* buffer, const std::vector<uint8_t>& bytes) {
    void* copy = SMemAlloc(bytes.size(), __FILE__, __LINE__, 0);
    std::memcpy(copy, bytes.data(), bytes.size());
    if (buffer) {
        SMemFree(buffer, __FILE__, __LINE__, 0);
    }
    return copy;
}

void GiveFile(CMapObjGroup* group, const std::vector<uint8_t>& bytes) {
    group->m_filePtr = Replace(group->m_filePtr, bytes);
    group->m_fileSize = static_cast<int32_t>(bytes.size());
}

// SFileOpenFile without CMap::SafeOpen's fatal error: false, nothing open, for a file that is not there.
bool TryOpen(const char* fileName, SFileImpl** file) {
    *file = nullptr;
    if (SFileOpenFile(fileName, file) && *file) {
        return true;
    }
    *file = nullptr;
    return false;
}

// The group's index in its root, or false for one not in it.
bool IndexOf(const CMapObj* mapObj, const CMapObjGroup* group, uint32_t& index) {
    for (uint32_t i = 0; i < static_cast<uint32_t>(mapObj->m_groupInfoCount); i++) {
        if (mapObj->m_mapObjGroupArray[i] == group) {
            index = i;
            return true;
        }
    }
    return false;
}

}

namespace ModernWmoLoad {

void RebuildRoot(CMapObj* mapObj) {
    const uint8_t* file = static_cast<const uint8_t*>(mapObj->m_pWmoData);
    size_t size = static_cast<size_t>(mapObj->m_wmoFileSize);
    if (ModernWmo::IsClientRoot(file, size)) {
        return;
    }
    std::vector<uint8_t> out;
    std::string error;
    if (!ModernWmo::RebuildRoot(file, size, RetailName, out, error)) {
        // Never left to the client's reader, which reads a root by position.
        Blizzard::Log::Printf(1, LOG_FILE, "ModernWmo: %s left empty: %s\n", mapObj->m_wmoName, error.c_str());
        out = ModernWmo::EmptyRoot();
    } else {
        Blizzard::Log::Printf(1, LOG_FILE, "ModernWmo: rebuilt %s\n", mapObj->m_wmoName);
    }
    mapObj->m_pWmoData = Replace(mapObj->m_pWmoData, out);
    mapObj->m_wmoFileSize = static_cast<int32_t>(out.size());
}

bool OpenGroup(CMapObj* mapObj, uint32_t index, char* fileName, size_t size, SFileImpl** file) {
    if (!IsRebuilt(mapObj)) {
        CMap::SafeOpen(fileName, file);
        return true;
    }
    // The group under the root's own name first (a root exported beside its groups, in a patch), then by GFID.
    if (TryOpen(fileName, file)) {
        return true;
    }
    uint32_t fileDataId =
        ModernWmo::GroupFileDataId(static_cast<const uint8_t*>(mapObj->m_pWmoData), mapObj->m_wmoFileSize, index);
    if (fileDataId) {
        SStrCopy(fileName, RetailName(fileDataId, "wmo").c_str(), static_cast<uint32_t>(size));
        if (TryOpen(fileName, file)) {
            return true;
        }
    }
    Blizzard::Log::Printf(1, LOG_FILE, "ModernWmo: group %u of %s (%s) is not there, left empty\n", index,
        mapObj->m_wmoName, fileName);
    return false;
}

void CreateEmptyGroup(CMapObj* mapObj, uint32_t index) {
    CMapObjGroup* group = mapObj->m_mapObjGroupArray[index];
    group->m_parent = mapObj;
    GiveFile(group, EmptyGroupFile(mapObj, index));
    group->Create();
}

void RebuildGroup(CMapObjGroup* group) {
    CMapObj* mapObj = group->m_parent;
    const uint8_t* file = static_cast<const uint8_t*>(group->m_filePtr);
    size_t size = static_cast<size_t>(group->m_fileSize);
    bool rebuiltRoot = IsRebuilt(mapObj);
    if (!rebuiltRoot && ModernWmo::IsClientGroup(file, size)) {
        return;
    }
    ModernWmo::RootFacts facts;
    facts.materials = static_cast<uint32_t>(mapObj->m_materialsCount);
    facts.doodads = static_cast<uint32_t>(mapObj->m_doodadDefCount);
    facts.clientLiquids = ClientLiquids(mapObj);
    std::vector<uint8_t> out;
    std::string reason;
    if (ModernWmo::RebuildGroup(file, size, facts, out, reason)) {
        GiveFile(group, out);
        return;
    }
    uint32_t index = 0;
    if (!rebuiltRoot || !IndexOf(mapObj, group, index)) {
        Blizzard::Log::Printf(1, LOG_FILE, "ModernWmo: a group of %s left as read: %s\n", mapObj->m_wmoName,
            reason.c_str());
        return;
    }
    Blizzard::Log::Printf(1, LOG_FILE, "ModernWmo: group %u of %s left empty: %s\n", index, mapObj->m_wmoName,
        reason.c_str());
    GiveFile(group, EmptyGroupFile(mapObj, index));
}

void SkipAttenuationWithoutColours(CMapObjGroup* group) {
    if (!group->m_colorVertexList || group->m_colorVertexListSize <= 0) {
        group->m_unkLoadedFlag |= CMapObjGroup::RUNTIME_FLAGS::TRANS_VERTEX_ATTENUATION_HANDLED;
    }
}

}

#endif
