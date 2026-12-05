// SPDX-License-Identifier: GPL-3.0-or-later
#include "Tools/Tests/Bytes.h"
#include "Tools/Tests/Check.h"
#include "WoW/Source/WorldClient/ModernWmo.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

// Rebuilds of map object files a later client wrote into the layout the 3.3.5 loader reads by position.

using Bytes = std::vector<uint8_t>;

namespace {

constexpr uint32_t Tag(const char (&s)[5]) {
    return static_cast<uint32_t>(s[0]) << 24 | static_cast<uint32_t>(s[1]) << 16 | static_cast<uint32_t>(s[2]) << 8
        | static_cast<uint32_t>(s[3]);
}

void AppendU16(Bytes& b, uint16_t v) {
    b.resize(b.size() + 2);
    PutU16(b, b.size() - 2, v);
}

void AppendF(Bytes& b, float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    AppendU32(b, bits);
}

Bytes Chunk(const char (&tag)[5], const Bytes& data) {
    Bytes out;
    AppendU32(out, Tag(tag));
    AppendU32(out, static_cast<uint32_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

Bytes Cat(std::initializer_list<Bytes> parts) {
    Bytes out;
    for (const Bytes& part : parts) {
        out.insert(out.end(), part.begin(), part.end());
    }
    return out;
}

Bytes U32s(std::initializer_list<uint32_t> values) {
    Bytes out;
    for (uint32_t v : values) {
        AppendU32(out, v);
    }
    return out;
}

Bytes Zeros(size_t n) { return Bytes(n, 0); }

Bytes Text(const std::string& s) { return Bytes(s.begin(), s.end()); }

struct Seen {
    uint32_t tag;
    Bytes data;
};

std::vector<Seen> Walk(const Bytes& file, size_t from = 0, size_t to = SIZE_MAX) {
    std::vector<Seen> out;
    size_t end = to < file.size() ? to : file.size();
    for (size_t at = from; at + 8 <= end;) {
        uint32_t size = GetU32(file, at + 4);
        if (size > end - at - 8) {
            break;
        }
        out.push_back({ GetU32(file, at), Bytes(file.begin() + at + 8, file.begin() + at + 8 + size) });
        at += 8 + size;
    }
    return out;
}

// A copy: the chunks searched are often a temporary.
std::optional<Seen> Find(const std::vector<Seen>& chunks, uint32_t tag) {
    for (const Seen& c : chunks) {
        if (c.tag == tag) {
            return c;
        }
    }
    return std::nullopt;
}

std::vector<uint32_t> Tags(const std::vector<Seen>& chunks) {
    std::vector<uint32_t> out;
    for (const Seen& c : chunks) {
        out.push_back(c.tag);
    }
    return out;
}

std::string NameAt(const Bytes& names, uint32_t offset) {
    return offset < names.size() ? std::string(reinterpret_cast<const char*>(names.data() + offset)) : std::string("<past>");
}

std::string Named(uint32_t id, const char* extension) {
    return "retail\\" + std::to_string(id) + "." + extension;
}

// MOHD: groups at 0x04, flags at 0x3C.
Bytes Header(uint16_t flags = 0, uint32_t groups = 1) {
    Bytes h = Zeros(64);
    PutU32(h, 0x04, groups);
    PutU16(h, 0x3C, flags);
    return h;
}

// MOMT: shader 0x04, texture_1 0x0C, texture_2 0x18, texture_3 0x24.
Bytes Material(uint32_t shader, uint32_t first, uint32_t second, uint32_t third = 0) {
    Bytes m = Zeros(64);
    PutU32(m, 0x04, shader);
    PutU32(m, 0x0C, first);
    PutU32(m, 0x18, second);
    PutU32(m, 0x24, third);
    return m;
}

// MODD: name index in the low 24 bits, flags in the top byte.
Bytes Doodad(uint32_t nameIndex, uint8_t flags = 0) {
    Bytes d = Zeros(40);
    PutU32(d, 0, nameIndex | static_cast<uint32_t>(flags) << 24);
    return d;
}

const uint32_t CLIENT_ROOT_ORDER[] = { Tag("MVER"), Tag("MOHD"), Tag("MOTX"), Tag("MOMT"), Tag("MOGN"), Tag("MOGI"),
    Tag("MOSB"), Tag("MOPV"), Tag("MOPT"), Tag("MOPR"), Tag("MOVV"), Tag("MOVB"), Tag("MOLT"), Tag("MODS"), Tag("MODN"),
    Tag("MODD"), Tag("MFOG") };

Bytes ClientRoot() {
    return Cat({ Chunk("MVER", U32s({ 17 })), Chunk("MOHD", Header()), Chunk("MOTX", Text(std::string("a.blp\0", 6))),
        Chunk("MOMT", Material(0, 0, 0)), Chunk("MOGN", Zeros(4)), Chunk("MOGI", Zeros(32)), Chunk("MOSB", Zeros(4)),
        Chunk("MOPV", {}), Chunk("MOPT", {}), Chunk("MOPR", {}), Chunk("MOVV", {}), Chunk("MOVB", {}), Chunk("MOLT", {}),
        Chunk("MODS", Zeros(32)), Chunk("MODN", Text(std::string("d.m2\0", 5))), Chunk("MODD", Doodad(0)),
        Chunk("MFOG", Zeros(48)) });
}

// A later client's root: no MOTX or MODN, textures and doodads by FileDataID, the skybox by MOSI, groups by GFID.
Bytes LaterRoot(uint16_t headerFlags, const Bytes& materials, const Bytes& doodads, const Bytes& doodadIds) {
    return Cat({ Chunk("MVER", U32s({ 17 })), Chunk("MOHD", Header(headerFlags, 2)), Chunk("MOMT", materials),
        Chunk("MOUV", Zeros(16)), Chunk("MOGN", Zeros(4)), Chunk("MOGI", Zeros(64)), Chunk("MOSI", U32s({ 5000 })),
        Chunk("MODS", Zeros(32)), Chunk("MODI", doodadIds), Chunk("MODD", doodads), Chunk("MFOG", Zeros(48)),
        Chunk("GFID", U32s({ 7001, 7002 })) });
}

bool Rebuild(const Bytes& file, Bytes& out) {
    std::string error;
    return ModernWmo::RebuildRoot(file.data(), file.size(), Named, out, error);
}

// MOGP header: flags at 0x08, box 0x0C to 0x24, batch counts at 0x28 (trans), 0x2A (int), 0x2C (ext), liquid 0x34.
Bytes GroupHeader(uint32_t flags, uint16_t batches = 1) {
    Bytes h = Zeros(0x44);
    PutU32(h, 0x08, flags);
    PutU16(h, 0x2C, batches);
    return h;
}

Bytes Group(const Bytes& header, std::initializer_list<Bytes> subChunks) {
    Bytes body = header;
    for (const Bytes& c : subChunks) {
        body.insert(body.end(), c.begin(), c.end());
    }
    return Cat({ Chunk("MVER", U32s({ 17 })), Chunk("MOGP", body) });
}

Bytes Vertices(std::initializer_list<float> xyz) {
    Bytes out;
    for (float v : xyz) {
        AppendF(out, v);
    }
    return out;
}

// MOBA: box (6 x int16), index start u32 0x0C, index count u16 0x10, vertex start 0x12, end 0x14, flags 0x16,
// material 0x17; a wide batch keeps its material as u16 at 0x0A.
Bytes Batch(uint32_t indexStart, uint16_t indexCount, uint16_t vertexEnd, uint8_t flags, uint8_t material,
    uint16_t wideMaterial = 0) {
    Bytes b = Zeros(24);
    PutU16(b, 0x0A, wideMaterial);
    PutU32(b, 0x0C, indexStart);
    PutU16(b, 0x10, indexCount);
    PutU16(b, 0x14, vertexEnd);
    b[0x16] = flags;
    b[0x17] = material;
    return b;
}

Bytes Bsp() {
    Bytes node = Zeros(16);
    PutU16(node, 0, 4);
    return Cat({ Chunk("MOBN", node), Chunk("MOBR", {}) });
}

// Three vertices, one triangle, one batch over it.
Bytes TriangleGroup(uint32_t flags, const Bytes& faces, const Bytes& indices, const Bytes& batch,
    std::initializer_list<Bytes> more = {}) {
    Bytes header = GroupHeader(flags);
    Bytes body = Cat({ faces, indices, Chunk("MOVT", Vertices({ 1, 2, 3, -4, 5, 6, 7, -8, 9 })), Chunk("MONR", Zeros(36)),
        Chunk("MOTV", Zeros(24)), Chunk("MOBA", batch), Bsp() });
    for (const Bytes& c : more) {
        body.insert(body.end(), c.begin(), c.end());
    }
    return Cat({ Chunk("MVER", U32s({ 17 })), Chunk("MOGP", Cat({ header, body })) });
}

struct GroupView {
    Bytes header;
    std::vector<Seen> sub;
};

GroupView View(const Bytes& file) {
    GroupView v;
    std::vector<Seen> top = Walk(file);
    const std::optional<Seen> mogp = Find(top, Tag("MOGP"));
    if (!mogp || mogp->data.size() < 0x44) {
        return v;
    }
    v.header = Bytes(mogp->data.begin(), mogp->data.begin() + 0x44);
    v.sub = Walk(mogp->data, 0x44);
    return v;
}

ModernWmo::RootFacts Facts(uint32_t materials = 4, uint32_t doodads = 4) {
    ModernWmo::RootFacts facts;
    facts.materials = materials;
    facts.doodads = doodads;
    return facts;
}

bool RebuildGroup(const Bytes& file, const ModernWmo::RootFacts& facts, Bytes& out, std::string& reason) {
    return ModernWmo::RebuildGroup(file.data(), file.size(), facts, out, reason);
}

}

TEST(ModernWmoClientRootIsTheClients) {
    Bytes root = ClientRoot();
    CHECK(ModernWmo::IsClientRoot(root.data(), root.size()));
    CHECK(!ModernWmo::IsRebuiltRoot(root.data(), root.size()));
}

TEST(ModernWmoLaterRootIsNotTheClients) {
    Bytes root = LaterRoot(0, Material(0, 100, 0), Doodad(0), U32s({ 9000 }));
    CHECK(!ModernWmo::IsClientRoot(root.data(), root.size()));

    // A root in the client's order that names its groups by FileDataID still needs those names.
    Bytes withIds = Cat({ ClientRoot(), Chunk("GFID", U32s({ 1 })) });
    CHECK(!ModernWmo::IsClientRoot(withIds.data(), withIds.size()));
}

TEST(ModernWmoRebuiltRootHasTheClientsOrder) {
    Bytes out;
    CHECK(Rebuild(LaterRoot(0, Material(0, 100, 0), Doodad(0), U32s({ 9000 })), out));
    std::vector<uint32_t> tags = Tags(Walk(out));
    CHECK(tags.size() >= 17);
    for (size_t i = 0; i < 17 && i < tags.size(); i++) {
        CHECK(tags[i] == CLIENT_ROOT_ORDER[i]);
    }
    CHECK(ModernWmo::IsClientRoot(out.data(), out.size()) == false);   // it keeps GFID
    CHECK(ModernWmo::IsRebuiltRoot(out.data(), out.size()));
}

TEST(ModernWmoRootTexturesNamedByFileDataId) {
    Bytes materials = Cat({ Material(0, 100, 0), Material(3, 100, 200, 300) });
    Bytes out;
    CHECK(Rebuild(LaterRoot(0, materials, Doodad(0), U32s({ 9000 })), out));
    std::vector<Seen> chunks = Walk(out);
    const std::optional<Seen> motx = Find(chunks, Tag("MOTX"));
    const std::optional<Seen> momt = Find(chunks, Tag("MOMT"));
    CHECK(motx && momt && momt->data.size() == 128);
    if (!motx || !momt || momt->data.size() != 128) {
        return;
    }
    CHECK(NameAt(motx->data, GetU32(momt->data, 0x0C)) == "retail\\100.blp");
    CHECK(NameAt(motx->data, GetU32(momt->data, 0x18)) == "");
    CHECK(NameAt(motx->data, GetU32(momt->data, 64 + 0x0C)) == "retail\\100.blp");
    CHECK(GetU32(momt->data, 0x0C) == GetU32(momt->data, 64 + 0x0C));   // one name per id
    CHECK(NameAt(motx->data, GetU32(momt->data, 64 + 0x18)) == "retail\\200.blp");
    CHECK(GetU32(momt->data, 64 + 0x24) == 0);   // the client reads no third texture
}

TEST(ModernWmoRootKeepsItsOwnTextureNames) {
    Bytes root = Cat({ ClientRoot(), Chunk("GFID", U32s({ 1 })) });
    Bytes out;
    CHECK(Rebuild(root, out));
    const std::optional<Seen> motx = Find(Walk(out), Tag("MOTX"));
    CHECK(motx && NameAt(motx->data, 0) == "a.blp");
}

TEST(ModernWmoRootShadersTakeTheirStockFamily) {
    Bytes materials = Cat({ Material(13, 1, 2), Material(7, 1, 2), Material(23, 1, 2), Material(6, 1, 2) });
    Bytes out;
    CHECK(Rebuild(LaterRoot(0, materials, Doodad(0), U32s({ 9000 })), out));
    const std::optional<Seen> momt = Find(Walk(out), Tag("MOMT"));
    CHECK(momt && momt->data.size() == 256);
    if (!momt || momt->data.size() != 256) {
        return;
    }
    CHECK(GetU32(momt->data, 0x04) == 4);         // TwoLayerDiffuseOpaque, classic path: opaque
    CHECK(GetU32(momt->data, 64 + 0x04) == 5);    // TwoLayerEnvMetal: env metal
    CHECK(GetU32(momt->data, 128 + 0x04) == 0);   // the four-layer shader: diffuse
    CHECK(GetU32(momt->data, 192 + 0x04) == 6);   // the client's own

    Bytes unified;
    CHECK(Rebuild(LaterRoot(0x2, Material(13, 1, 2), Doodad(0), U32s({ 9000 })), unified));
    const std::optional<Seen> unifiedMomt = Find(Walk(unified), Tag("MOMT"));
    CHECK(unifiedMomt && GetU32(unifiedMomt->data, 0x04) == 6);   // the unified path has the composite
}

TEST(ModernWmoRootDoodadsNamedByFileDataId) {
    Bytes doodads = Cat({ Doodad(1, 0x01), Doodad(0), Doodad(5) });
    Bytes out;
    CHECK(Rebuild(LaterRoot(0, Material(0, 1, 0), doodads, U32s({ 9000, 9001 })), out));
    std::vector<Seen> chunks = Walk(out);
    const std::optional<Seen> modn = Find(chunks, Tag("MODN"));
    const std::optional<Seen> modd = Find(chunks, Tag("MODD"));
    CHECK(modn && modd && modd->data.size() == 120);
    if (!modn || !modd || modd->data.size() != 120) {
        return;
    }
    uint32_t first = GetU32(modd->data, 0);
    CHECK(NameAt(modn->data, first & 0xFFFFFF) == "retail\\9001.m2");
    CHECK((first >> 24) == 0x01);   // the flags byte stays
    CHECK(NameAt(modn->data, GetU32(modd->data, 40) & 0xFFFFFF) == "retail\\9000.m2");
    CHECK(NameAt(modn->data, GetU32(modd->data, 80) & 0xFFFFFF) == "");   // an index past MODI names nothing
}

TEST(ModernWmoRootSkyboxNamedByFileDataId) {
    Bytes out;
    CHECK(Rebuild(LaterRoot(0, Material(0, 1, 0), Doodad(0), U32s({ 9000 })), out));
    const std::optional<Seen> mosb = Find(Walk(out), Tag("MOSB"));
    CHECK(mosb && NameAt(mosb->data, 0) == "retail\\5000.m2");
}

TEST(ModernWmoRootMissingTablesWrittenEmpty) {
    Bytes out;
    CHECK(Rebuild(LaterRoot(0, Material(0, 1, 0), Doodad(0), U32s({ 9000 })), out));
    std::vector<Seen> chunks = Walk(out);
    const std::optional<Seen> mopv = Find(chunks, Tag("MOPV"));
    const std::optional<Seen> molt = Find(chunks, Tag("MOLT"));
    CHECK(mopv && mopv->data.empty());
    CHECK(molt && molt->data.empty());
}

TEST(ModernWmoRootWithoutHeaderRefused) {
    Bytes root = Cat({ Chunk("MVER", U32s({ 17 })), Chunk("MOMT", Material(0, 1, 0)) });
    Bytes out;
    std::string error;
    CHECK(!ModernWmo::RebuildRoot(root.data(), root.size(), Named, out, error));
    CHECK(!error.empty());
}

TEST(ModernWmoGroupFileDataIds) {
    Bytes root = LaterRoot(0, Material(0, 1, 0), Doodad(0), U32s({ 9000 }));
    CHECK(ModernWmo::GroupFileDataId(root.data(), root.size(), 0) == 7001);
    CHECK(ModernWmo::GroupFileDataId(root.data(), root.size(), 1) == 7002);
    CHECK(ModernWmo::GroupFileDataId(root.data(), root.size(), 2) == 0);

    Bytes out;
    CHECK(Rebuild(root, out));
    CHECK(ModernWmo::GroupFileDataId(out.data(), out.size(), 1) == 7002);

    Bytes client = ClientRoot();
    CHECK(ModernWmo::GroupFileDataId(client.data(), client.size(), 0) == 0);
}

TEST(ModernWmoClientGroupIsTheClients) {
    // Flags 0x1 (BSP) and 0x4 (vertex colours): MOBN, MOBR then MOCV.
    Bytes group = TriangleGroup(0x5, Chunk("MOPY", Zeros(2)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }),
        Batch(0, 3, 2, 0, 0), { Chunk("MOCV", Zeros(12)) });
    CHECK(ModernWmo::IsClientGroup(group.data(), group.size()));
}

// Tools that wrote files the client reads today give MOGP the header's size alone, or more than the file holds; the
// client reads the group by position from 20 bytes in, so such a group is still its own.
TEST(ModernWmoClientGroupWhateverMogpSizeIsTheClients) {
    Bytes group = TriangleGroup(0x5, Chunk("MOPY", Zeros(2)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }),
        Batch(0, 3, 2, 0, 0), { Chunk("MOCV", Zeros(12)) });
    Bytes headerOnly = group;
    PutU32(headerOnly, 16, 0x44);
    CHECK(ModernWmo::IsClientGroup(headerOnly.data(), headerOnly.size()));
    Bytes pastTheFile = group;
    PutU32(pastTheFile, 16, static_cast<uint32_t>(group.size()) + 400);
    CHECK(ModernWmo::IsClientGroup(pastTheFile.data(), pastTheFile.size()));
}

TEST(ModernWmoLaterGroupIsNotTheClients) {
    Bytes wide = TriangleGroup(0x1, Chunk("MPY2", Zeros(4)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }), Batch(0, 3, 2, 0, 0));
    CHECK(!ModernWmo::IsClientGroup(wide.data(), wide.size()));
    // Colours asked for by the flags but missing.
    Bytes noColours = TriangleGroup(0x5, Chunk("MOPY", Zeros(2)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }), Batch(0, 3, 2, 0, 0));
    CHECK(!ModernWmo::IsClientGroup(noColours.data(), noColours.size()));
}

TEST(ModernWmoGroupWideFacesNarrowed) {
    Bytes faces;
    for (uint16_t material : { uint16_t(2), uint16_t(0xFFFF), uint16_t(9) }) {
        AppendU16(faces, 0x0120);   // flags: 0x20 in the client's byte, 0x100 (MOQG ground type) beyond it
        AppendU16(faces, material);
    }
    Bytes group = TriangleGroup(0x1, Chunk("MPY2", faces), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }), Batch(0, 3, 2, 0, 0));
    Bytes out;
    std::string reason;
    CHECK(RebuildGroup(group, Facts(4), out, reason));
    GroupView v = View(out);
    const std::optional<Seen> mopy = Find(v.sub, Tag("MOPY"));
    CHECK(mopy && mopy->data == (Bytes{ 0x20, 2, 0x20, 0xFF, 0x20, 0xFF }));   // 9 is past the root's 4 materials
    CHECK(ModernWmo::IsClientGroup(out.data(), out.size()));
}

TEST(ModernWmoGroupWideFaceMaterialPastAByteRefused) {
    Bytes faces;
    AppendU16(faces, 0);
    AppendU16(faces, 300);
    Bytes group = TriangleGroup(0x1, Chunk("MPY2", faces), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }), Batch(0, 3, 2, 0, 0));
    Bytes out;
    std::string reason;
    CHECK(!RebuildGroup(group, Facts(400), out, reason));
    CHECK(!reason.empty());
}

TEST(ModernWmoGroupWideIndicesNarrowed) {
    Bytes group = TriangleGroup(0x1, Chunk("MOPY", Zeros(2)), Chunk("MOVX", U32s({ 0, 1, 2 })), Batch(0, 3, 2, 0, 0));
    Bytes out;
    std::string reason;
    CHECK(RebuildGroup(group, Facts(), out, reason));
    const std::optional<Seen> movi = Find(View(out).sub, Tag("MOVI"));
    CHECK(movi && movi->data == (Bytes{ 0, 0, 1, 0, 2, 0 }));

    Bytes far = TriangleGroup(0x1, Chunk("MOPY", Zeros(2)), Chunk("MOVX", U32s({ 0, 1, 70000 })), Batch(0, 3, 2, 0, 0));
    CHECK(!RebuildGroup(far, Facts(), out, reason));
}

TEST(ModernWmoGroupWideBatchGetsMaterialAndBox) {
    Bytes group = TriangleGroup(0x1, Chunk("MOPY", Zeros(2)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }),
        Batch(0, 3, 2, 0x2 | 0x1, 0, 3));
    Bytes out;
    std::string reason;
    CHECK(RebuildGroup(group, Facts(4), out, reason));
    const std::optional<Seen> moba = Find(View(out).sub, Tag("MOBA"));
    CHECK(moba && moba->data.size() == 24);
    if (!moba || moba->data.size() != 24) {
        return;
    }
    CHECK(moba->data[0x17] == 3);
    CHECK(moba->data[0x16] == 0x1);   // the wide flag cleared, the others kept
    // Vertices (1,2,3) (-4,5,6) (7,-8,9): the box rounded outwards.
    CHECK(static_cast<int16_t>(GetU16(moba->data, 0x00)) == -4);
    CHECK(static_cast<int16_t>(GetU16(moba->data, 0x02)) == -8);
    CHECK(static_cast<int16_t>(GetU16(moba->data, 0x04)) == 3);
    CHECK(static_cast<int16_t>(GetU16(moba->data, 0x06)) == 7);
    CHECK(static_cast<int16_t>(GetU16(moba->data, 0x08)) == 5);
    CHECK(static_cast<int16_t>(GetU16(moba->data, 0x0A)) == 9);
}

TEST(ModernWmoGroupWithoutBspRefused) {
    Bytes header = GroupHeader(0x0);
    Bytes group = Group(header, { Chunk("MOPY", Zeros(2)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }),
        Chunk("MOVT", Zeros(36)), Chunk("MOBA", Batch(0, 3, 2, 0, 0)) });
    Bytes out;
    std::string reason;
    CHECK(!RebuildGroup(group, Facts(), out, reason));
    CHECK(!reason.empty());
}

TEST(ModernWmoGroupFlagsWithoutChunksCleared) {
    // Light refs (0x200), colours (0x4), second coordinates (0x2000000), strips (0x20000): none of their chunks.
    Bytes group = TriangleGroup(0x1 | 0x200 | 0x4 | 0x2000000 | 0x20000, Chunk("MOPY", Zeros(2)),
        Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }), Batch(0, 3, 2, 0, 0));
    Bytes out;
    std::string reason;
    CHECK(RebuildGroup(group, Facts(), out, reason));
    GroupView v = View(out);
    CHECK(GetU32(v.header, 0x08) == 0x1);
    CHECK(ModernWmo::IsClientGroup(out.data(), out.size()));
}

TEST(ModernWmoGroupStreamsPaddedToTheVertices) {
    Bytes header = GroupHeader(0x1 | 0x4);
    Bytes group = Group(header, { Chunk("MOPY", Zeros(2)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }), Chunk("MOVT", Zeros(36)),
        Chunk("MOBA", Batch(0, 3, 2, 0, 0)), Bsp(), Chunk("MOCV", Zeros(4)) });
    Bytes out;
    std::string reason;
    CHECK(RebuildGroup(group, Facts(), out, reason));
    GroupView v = View(out);
    const std::optional<Seen> monr = Find(v.sub, Tag("MONR"));
    const std::optional<Seen> motv = Find(v.sub, Tag("MOTV"));
    const std::optional<Seen> mocv = Find(v.sub, Tag("MOCV"));
    CHECK(monr && monr->data.size() == 36);
    CHECK(motv && motv->data.size() == 24);
    CHECK(mocv && mocv->data.size() == 12);
}

TEST(ModernWmoGroupDoodadRefsPastTheRootDropped) {
    Bytes refs;
    AppendU16(refs, 1);
    AppendU16(refs, 7);
    Bytes group = TriangleGroup(0x1 | 0x800, Chunk("MOPY", Zeros(2)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }),
        Batch(0, 3, 2, 0, 0), { Chunk("MODR", refs) });
    Bytes out;
    std::string reason;
    CHECK(RebuildGroup(group, Facts(4, 2), out, reason));
    const std::optional<Seen> modr = Find(View(out).sub, Tag("MODR"));
    CHECK(modr && modr->data == (Bytes{ 1, 0 }));

    CHECK(RebuildGroup(group, Facts(4, 0), out, reason));
    GroupView none = View(out);
    CHECK(!Find(none.sub, Tag("MODR")));
    CHECK((GetU32(none.header, 0x08) & 0x800) == 0);
}

TEST(ModernWmoGroupLiquidTrimmedOrLeftOut) {
    // 2x2 vertices, 1x1 tile, material 1, then 3 bytes of padding a later file may carry.
    Bytes liquid = U32s({ 2, 2, 1, 1 });
    liquid.resize(liquid.size() + 12, 0);
    AppendU16(liquid, 1);
    liquid.resize(liquid.size() + 4 * 8 + 1 + 3, 0);
    Bytes header = GroupHeader(0x1 | 0x1000);
    PutU32(header, 0x34, 5);
    Bytes group = Group(header, { Chunk("MOPY", Zeros(2)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }), Chunk("MOVT", Zeros(36)),
        Chunk("MONR", Zeros(36)), Chunk("MOTV", Zeros(24)), Chunk("MOBA", Batch(0, 3, 2, 0, 0)), Bsp(), Chunk("MLIQ", liquid) });
    Bytes out;
    std::string reason;
    CHECK(RebuildGroup(group, Facts(4), out, reason));
    const std::optional<Seen> mliq = Find(View(out).sub, Tag("MLIQ"));
    CHECK(mliq && mliq->data.size() == 30 + 32 + 1);

    // Its material past the root's: left out, and the group's liquid set to none.
    CHECK(RebuildGroup(group, Facts(1), out, reason));
    GroupView dropped = View(out);
    CHECK(!Find(dropped.sub, Tag("MLIQ")));
    CHECK((GetU32(dropped.header, 0x08) & 0x1000) == 0);
    CHECK(GetU32(dropped.header, 0x34) == 15);
}

TEST(ModernWmoGroupUnreachableDrawsNothing) {
    Bytes group = TriangleGroup(0x1 | 0x80, Chunk("MOPY", Zeros(2)), Chunk("MOVI", Bytes{ 0, 0, 1, 0, 2, 0 }), Batch(0, 3, 2, 0, 0));
    Bytes out;
    std::string reason;
    CHECK(RebuildGroup(group, Facts(), out, reason));
    GroupView v = View(out);
    const std::optional<Seen> moba = Find(v.sub, Tag("MOBA"));
    CHECK(moba && moba->data.empty());
    CHECK(GetU16(v.header, 0x2C) == 0);
}

TEST(ModernWmoEmptyGroupLoadsAsTheClientsAndDrawsNothing) {
    Bytes info = U32s({ 0x2000 | 0x8 | 0x4 | 0x800 | 0x1000 });   // indoor, outdoor, colours, doodads, liquid
    for (float f : { -1.0f, -2.0f, -3.0f, 4.0f, 5.0f, 6.0f }) {
        AppendF(info, f);
    }
    AppendU32(info, 0x20);
    Bytes group = ModernWmo::EmptyGroup(info.data(), false);
    CHECK(ModernWmo::IsClientGroup(group.data(), group.size()));

    GroupView v = View(group);
    uint32_t flags = GetU32(v.header, 0x08);
    CHECK(flags == (0x2000 | 0x8 | 0x80 | 0x1));
    CHECK(GetU32(v.header, 0x00) == 0x20);
    CHECK(std::memcmp(v.header.data() + 0x0C, info.data() + 0x04, 24) == 0);
    CHECK(GetU16(v.header, 0x28) == 0 && GetU16(v.header, 0x2A) == 0 && GetU16(v.header, 0x2C) == 0);
    CHECK(GetU32(v.header, 0x34) == 15);
    CHECK(Tags(v.sub) == (std::vector<uint32_t>{ Tag("MOPY"), Tag("MOVI"), Tag("MOVT"), Tag("MONR"), Tag("MOTV"),
        Tag("MOBA"), Tag("MOBN"), Tag("MOBR") }));
    Bytes leaf = Find(v.sub, Tag("MOBN"))->data;
    CHECK(leaf.size() == 16 && GetU16(leaf, 0) == 0x4 && GetU16(leaf, 2) == 0xFFFF && GetU16(leaf, 4) == 0xFFFF);
    CHECK(GetU16(leaf, 6) == 0);

    CHECK(GetU32(View(ModernWmo::EmptyGroup(info.data(), true)).header, 0x34) == 0);
    Bytes out;
    std::string reason;
    CHECK(RebuildGroup(group, Facts(), out, reason));
}

// Every chunk of a later root and group cut short at every length: each rebuild answers (rebuilt or refused) and reads
// nothing past the chunk it was given.
Bytes ChunkOf(uint32_t tag, const Bytes& data) {
    Bytes out;
    AppendU32(out, tag);
    AppendU32(out, static_cast<uint32_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

TEST(ModernWmoChunksCutShortAnswered) {
    Bytes root = LaterRoot(0x2, Cat({ Material(0, 100, 0), Material(12, 100, 200, 300) }), Doodad(0), U32s({ 9000 }));
    std::vector<Seen> top = Walk(root);
    size_t answered = 0;
    for (size_t i = 0; i < top.size(); i++) {
        for (size_t keep = 0; keep < top[i].data.size(); keep++) {
            Bytes cut;
            for (size_t j = 0; j < top.size(); j++) {
                Bytes data = top[j].data;
                if (j == i) {
                    data.resize(keep);
                }
                Bytes chunk = ChunkOf(top[j].tag, data);
                cut.insert(cut.end(), chunk.begin(), chunk.end());
            }
            Bytes out;
            std::string error;
            ModernWmo::IsClientRoot(cut.data(), cut.size());
            if (ModernWmo::RebuildRoot(cut.data(), cut.size(), Named, out, error)) {
                CHECK(ModernWmo::IsRebuiltRoot(out.data(), out.size()));
            }
            answered++;
        }
    }

    Bytes group = TriangleGroup(0x1 | 0x4, Chunk("MPY2", Zeros(4)), Chunk("MOVX", U32s({ 0, 1, 2 })),
        Batch(0, 3, 2, 0x2, 0, 3));
    GroupView v = View(group);
    for (size_t i = 0; i < v.sub.size(); i++) {
        for (size_t keep = 0; keep < v.sub[i].data.size(); keep++) {
            Bytes mogp = v.header;
            for (size_t j = 0; j < v.sub.size(); j++) {
                Bytes data = v.sub[j].data;
                if (j == i) {
                    data.resize(keep);
                }
                Bytes chunk = ChunkOf(v.sub[j].tag, data);
                mogp.insert(mogp.end(), chunk.begin(), chunk.end());
            }
            Bytes cut = Cat({ Chunk("MVER", U32s({ 17 })), Chunk("MOGP", mogp) });
            Bytes out;
            std::string reason;
            ModernWmo::IsClientGroup(cut.data(), cut.size());
            if (RebuildGroup(cut, Facts(4), out, reason)) {
                CHECK(ModernWmo::IsClientGroup(out.data(), out.size()));
            }
            answered++;
        }
    }
    CHECK(answered > 100);
}

TEST(ModernWmoRootPastTheGroupLimitRefused) {
    Bytes root = LaterRoot(0, Material(0, 100, 0), Doodad(0), U32s({ 9000 }));
    std::vector<Seen> top = Walk(root);
    Bytes many;
    for (Seen& c : top) {
        Bytes chunk = ChunkOf(c.tag, c.tag == Tag("MOGI") ? Zeros(32 * (ModernWmo::MAX_GROUPS + 1)) : c.data);
        many.insert(many.end(), chunk.begin(), chunk.end());
    }
    Bytes out;
    std::string error;
    CHECK(!ModernWmo::RebuildRoot(many.data(), many.size(), Named, out, error));
    CHECK(!error.empty());
}

TEST(ModernWmoEmptyRootHasNothing) {
    Bytes root = ModernWmo::EmptyRoot();
    CHECK(ModernWmo::IsRebuiltRoot(root.data(), root.size()));
    std::vector<Seen> chunks = Walk(root);
    std::vector<uint32_t> tags = Tags(chunks);
    for (size_t i = 0; i < 17; i++) {
        CHECK(i < tags.size() && tags[i] == CLIENT_ROOT_ORDER[i]);
    }
    CHECK(Find(chunks, Tag("MOGI"))->data.empty());
    CHECK(Find(chunks, Tag("MOMT"))->data.empty());
    CHECK(Find(chunks, Tag("MODD"))->data.empty());
    Bytes skybox = Find(chunks, Tag("MOSB"))->data;
    CHECK(!skybox.empty() && skybox[0] == 0);   // the client reads the skybox's first byte
}

// Real files: WOWDECOMP_WMO_CORPUS names a folder of .wmo files (roots and their groups, any later client, each named
// <FileDataID>.wmo as a CASC export writes them). Skipped when unset. Every root must rebuild into the client's order;
// every group must rebuild or give its reason, against the facts of the root whose GFID names it (or wide facts).
TEST(ModernWmoCorpus) {
    const char* folder = std::getenv("WOWDECOMP_WMO_CORPUS");
    if (!folder || !*folder) {
        return;
    }
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (entry.is_regular_file() && entry.path().extension() == ".wmo") {
            files.push_back(entry.path());
        }
    }
    auto read = [](const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    std::map<uint32_t, ModernWmo::RootFacts> owners;
    size_t roots = 0, groups = 0, owned = 0, refused = 0, wideFaces = 0, wideIndices = 0, liquids = 0;
    for (const auto& path : files) {
        Bytes file = read(path);
        std::vector<Seen> top = Walk(file);
        if (top.size() < 2 || top[1].tag != Tag("MOHD")) {
            continue;
        }
        roots++;
        Bytes out;
        std::string error;
        bool rebuilt = ModernWmo::RebuildRoot(file.data(), file.size(), Named, out, error);
        CHECK(rebuilt);
        if (!rebuilt) {
            std::printf("  root %s: %s\n", path.filename().string().c_str(), error.c_str());
            continue;
        }
        std::vector<uint32_t> tags = Tags(Walk(out));
        for (size_t i = 0; i < 17; i++) {
            CHECK(i < tags.size() && tags[i] == CLIENT_ROOT_ORDER[i]);
        }
        CHECK(ModernWmo::IsRebuiltRoot(out.data(), out.size()));
        const Bytes& mohd = top[1].data;
        ModernWmo::RootFacts facts;
        facts.materials = GetU32(mohd, 0x00);
        facts.doodads = GetU32(mohd, 0x14);
        facts.clientLiquids = (GetU16(mohd, 0x3C) & 0x4) != 0;
        for (uint32_t i = 0, count = GetU32(mohd, 0x04); i < count; i++) {
            if (uint32_t id = ModernWmo::GroupFileDataId(out.data(), out.size(), i)) {
                owners[id] = facts;
            }
        }
    }
    for (const auto& path : files) {
        Bytes file = read(path);
        std::vector<Seen> top = Walk(file);
        if (top.size() < 2 || top[1].tag != Tag("MOGP")) {
            continue;
        }
        groups++;
        std::vector<Seen> sub = Walk(top[1].data, 0x44);
        wideFaces += Find(sub, Tag("MPY2")).has_value();
        wideIndices += Find(sub, Tag("MOVX")).has_value();
        liquids += Find(sub, Tag("MLIQ")).has_value();
        uint32_t id = static_cast<uint32_t>(std::strtoul(path.stem().string().c_str(), nullptr, 10));
        auto owner = owners.find(id);
        owned += owner != owners.end();
        Bytes out;
        std::string reason;
        if (ModernWmo::RebuildGroup(file.data(), file.size(), owner != owners.end() ? owner->second : Facts(255, 65535),
                out, reason)) {
            CHECK(ModernWmo::IsClientGroup(out.data(), out.size()));
        } else {
            refused++;
            std::printf("  refused %s: %s\n", path.filename().string().c_str(), reason.c_str());
        }
    }
    std::printf("  corpus: %zu roots, %zu groups (%zu with their root, %zu MPY2, %zu MOVX, %zu MLIQ), %zu refused\n",
        roots, groups, owned, wideFaces, wideIndices, liquids, refused);
}

// Files in folders the client reads today: WOWDECOMP_WMO_CLIENT_CORPUS names a folder of .wmo files (stock, made for
// 3.3.5, or copied from a later client). Skipped when unset. Every one the client could read before must read as its
// own, so the loader leaves it as it is. Not counted against that: LOD group files ("_lod1.wmo", which 3.3.5 never
// opens) and a later client's files (a chunk 3.3.5 does not have, MOBS, MPY2, GFID and the like, or a root without
// MOTX), which the client could not read before and the loader now rebuilds.
TEST(ModernWmoClientCorpusLeftAlone) {
    const char* folder = std::getenv("WOWDECOMP_WMO_CLIENT_CORPUS");
    if (!folder || !*folder) {
        return;
    }
    std::set<uint32_t> clientRootTags(std::begin(CLIENT_ROOT_ORDER), std::end(CLIENT_ROOT_ORDER));
    clientRootTags.insert(Tag("MCVP"));
    std::set<uint32_t> clientGroupTags;
    for (const char* tag : { "MOPY", "MOVI", "MOVT", "MONR", "MOTV", "MOBA", "MOLR", "MODR", "MOBN", "MOBR", "MPBV",
             "MPBP", "MPBI", "MPBG", "MOCV", "MLIQ", "MORI", "MORB" }) {
        clientGroupTags.insert(static_cast<uint32_t>(tag[0]) << 24 | static_cast<uint32_t>(tag[1]) << 16
            | static_cast<uint32_t>(tag[2]) << 8 | static_cast<uint32_t>(tag[3]));
    }
    size_t roots = 0, groups = 0, lods = 0, later = 0, other = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".wmo") {
            continue;
        }
        std::ifstream in(entry.path(), std::ios::binary);
        Bytes file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        // By the second tag alone: the client reads a group whatever size its MOGP gives itself.
        uint32_t second = file.size() >= 16 ? GetU32(file, 12) : 0;
        bool root = second == Tag("MOHD");
        bool group = second == Tag("MOGP");
        roots += root;
        groups += group;
        bool client = root ? ModernWmo::IsClientRoot(file.data(), file.size())
            : group ? ModernWmo::IsClientGroup(file.data(), file.size()) : true;
        if (client) {
            continue;
        }
        std::string name = entry.path().filename().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        std::vector<Seen> chunks = root ? Walk(file) : Walk(file, 20 + 0x44);
        const std::set<uint32_t>& known = root ? clientRootTags : clientGroupTags;
        bool laterChunk = std::any_of(chunks.begin(), chunks.end(), [&](const Seen& c) { return !known.count(c.tag); });
        if (name.find("_lod") != std::string::npos) {
            lods++;
        } else if (laterChunk || (root && !Find(chunks, Tag("MOTX")))) {
            later++;
        } else {
            other++;
            std::printf("  not the client's: %s\n", entry.path().string().c_str());
        }
    }
    CHECK(other == 0);
    std::printf("  client corpus: %zu roots, %zu groups; not the client's: %zu LOD, %zu a later client's, %zu other\n",
        roots, groups, lods, later, other);
}
