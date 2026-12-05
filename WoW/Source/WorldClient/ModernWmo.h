// SPDX-License-Identifier: GPL-3.0-or-later
// Map object files (.wmo) written by later clients, rebuilt into the chunk order and record layouts the 3.3.5 loader
// reads by position (CMapObj::Load, CMapObjGroup::CreateDataPointers), so the client's own code draws them unchanged.
// Ported from WarcraftXL-Extensions/wxl-modern-wmo (branch dev, ba6c6d9b): its chunk tables, the FileDataID names,
// the shader families and the groups it leaves out. Device-free and client-free, so the tests build it alone.

#ifndef WOW_SOURCE_WORLDCLIENT_MODERNWMO_H
#define WOW_SOURCE_WORLDCLIENT_MODERNWMO_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ModernWmo {

// The name a FileDataID opens under, for an extension without its dot ("blp", "m2", "wmo").
using NameOf = std::function<std::string(uint32_t fileDataId, const char* extension)>;

// Whether a root file holds the client's chunks in the client's order and nothing a later client adds that the
// client would need (group or doodad FileDataIDs). False for a later client's root.
bool IsClientRoot(const uint8_t* file, size_t size);

// The most groups a root can have: CMapObj keeps them in an array of this many.
constexpr uint32_t MAX_GROUPS = 512;

// A root rebuilt for the client: every table in the client's order (one the file lacks written empty), textures,
// doodads and the skybox named by FileDataID given names through `nameOf`, shaders the client lacks drawn by their
// stock family, the group FileDataIDs (GFID) kept after the client's chunks with a mark that the root was rebuilt.
// False, with `error`, for a file without a whole MOHD or with more than MAX_GROUPS groups.
bool RebuildRoot(const uint8_t* file, size_t size, const NameOf& nameOf, std::vector<uint8_t>& out, std::string& error);

// A rebuilt root with nothing in it (no groups, materials or doodads), for one RebuildRoot refuses.
std::vector<uint8_t> EmptyRoot();

// Whether a root is one RebuildRoot made.
bool IsRebuiltRoot(const uint8_t* root, size_t size);

// The FileDataID GFID gives group `index` of a root, or 0 (no GFID, an index past it).
uint32_t GroupFileDataId(const uint8_t* root, size_t size, uint32_t index);

// What a group's rebuild needs of its root.
struct RootFacts {
    uint32_t materials = 0;
    uint32_t doodads = 0;
    bool clientLiquids = false;   // MOHD flag 0x4: MOGP's liquid is the client's own type.
};

// Whether a group file's MOGP sub-chunks begin in the order the client reads them for its flags, read where the client
// reads them: from MOGP's header, 20 bytes in, to the end of the file, whatever size MOGP gives itself.
bool IsClientGroup(const uint8_t* file, size_t size);

// A group rebuilt for the client: faces of a later client (MPY2) and 32-bit indices (MOVX) narrowed, batches naming
// their material by the wide id given it and a box, per-vertex streams as long as the vertices, flags without their
// chunk cleared, a liquid that does not fit its chunk or its root left out, doodad refs past the root's dropped,
// triangle strips dropped. False, with `reason`, for a group the client cannot draw.
bool RebuildGroup(const uint8_t* file, size_t size, const RootFacts& root, std::vector<uint8_t>& out, std::string& reason);

// A group file that draws nothing, for a group the client cannot have (its file missing, or refused by RebuildGroup),
// so the client loads it as it loads any other: the flags of `groupInfo` (the root's 32-byte MOGI record for it)
// without those that name a chunk, unreachable, its box and name, one BSP leaf without faces, no liquid.
std::vector<uint8_t> EmptyGroup(const uint8_t* groupInfo, bool clientLiquids);

}

#endif
