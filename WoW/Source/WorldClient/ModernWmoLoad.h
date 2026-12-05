// SPDX-License-Identifier: GPL-3.0-or-later
// The client's side of ModernWmo: CMapObj::Load, CMapObj::ReadGroup and CMapObjGroup::Create hand it the files they
// read, and it gives a later client's root and groups back rebuilt, in buffers the client frees as it frees its own.
// Files the client reads today stay as they are. Ported from WarcraftXL-Extensions/wxl-modern-wmo (dev, ba6c6d9b).

#ifndef WOW_SOURCE_WORLDCLIENT_MODERNWMOLOAD_H
#define WOW_SOURCE_WORLDCLIENT_MODERNWMOLOAD_H

#include <cstddef>
#include <cstdint>

class CMapObj;
class CMapObjGroup;
class SFileImpl;

namespace ModernWmoLoad {

// CMapObj::Load, before it reads the root: a later client's root rebuilt in place of the file read, or an empty root
// for one that cannot be.
void RebuildRoot(CMapObj* mapObj);

// CMapObj::ReadGroup: opens group `index`'s file into `file`. A rebuilt root's group opens under the root's name
// ("_000.wmo") when that file is there, else by its GFID FileDataID (`fileName` rewritten), else false, nothing open.
// Any other root's group opens as the client always opened it (CMap::SafeOpen).
bool OpenGroup(CMapObj* mapObj, uint32_t index, char* fileName, size_t size, SFileImpl** file);

// CMapObj::ReadGroup, for a group OpenGroup could not open: an empty group created in its place.
void CreateEmptyGroup(CMapObj* mapObj, uint32_t index);

// CMapObjGroup::Create, before it reads the group: a later client's group rebuilt. One a rebuilt root's that the
// client cannot draw is left empty; one of any other root's is left as read.
void RebuildGroup(CMapObjGroup* group);

// CMapObjGroup::Create, after it resets its runtime flags: a group without vertex colours (a later client's may have
// none) has none to attenuate at its portals.
void SkipAttenuationWithoutColours(CMapObjGroup* group);

}

#endif
