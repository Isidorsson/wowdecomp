// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from WarcraftXL-Extensions/wxl-modern-wmo (branch dev, ba6c6d9b): src/format, src/bind and the tag-driven
// readers of src/native, turned from in-place hooks into a rebuild the client's positional readers take as they are.

#include "WoW/Source/WorldClient/ModernWmo.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace ModernWmo {

namespace {

constexpr uint32_t Tag(const char (&s)[5]) {
    return static_cast<uint32_t>(s[0]) << 24 | static_cast<uint32_t>(s[1]) << 16 | static_cast<uint32_t>(s[2]) << 8
        | static_cast<uint32_t>(s[3]);
}

constexpr uint32_t VERSION = 17;

// Marks a root RebuildRoot made; never in a game file.
constexpr uint32_t TAG_REBUILT = Tag("MRBL");

constexpr uint32_t HEADER_SIZE = 64;        // MOHD
constexpr uint32_t HEADER_FLAGS_AT = 0x3C;  // MOHD flags, u16
constexpr uint16_t HEADER_UNIFIED = 0x2;    // groups drawn by UnifiedRender (which has the composite shader)
constexpr uint32_t MATERIAL_SIZE = 64;      // MOMT
constexpr uint32_t MATERIAL_SHADER_AT = 0x04;
constexpr uint32_t MATERIAL_TEXTURE_AT[] = { 0x0C, 0x18, 0x24 };
constexpr uint32_t STOCK_SHADERS = 7;
constexpr uint32_t DOODAD_SIZE = 40;        // MODD
constexpr uint32_t DOODAD_NAME_MASK = 0x00FFFFFF;

constexpr uint32_t GROUP_AT = 20;              // MOGP's header: after MVER (12 bytes) and MOGP's tag and size
constexpr uint32_t GROUP_HEADER_SIZE = 0x44;   // MOGP's fixed header
constexpr uint32_t GROUP_FLAGS_AT = 0x08;
constexpr uint32_t GROUP_BOX_AT = 0x0C;
constexpr uint32_t GROUP_BATCH_COUNTS_AT = 0x28;   // trans, int, ext: three u16
constexpr uint32_t GROUP_LIQUID_AT = 0x34;
constexpr uint32_t GROUP_NO_LIQUID = 15;          // MOGP's liquid of none when the root does not give the client's types

// MOGP flags and the chunks they announce, in the order CMapObjGroup::CreateOptionalDataPointers reads them.
constexpr uint32_t F_BSP = 0x1;
constexpr uint32_t F_COLORS = 0x4;
constexpr uint32_t F_UNREACHABLE = 0x80;
constexpr uint32_t F_LIGHTS = 0x200;
constexpr uint32_t F_PORTAL_BSP = 0x400;          // four chunks the client skips over
constexpr uint32_t F_DOODADS = 0x800;
constexpr uint32_t F_LIQUID = 0x1000;
constexpr uint32_t F_STRIPS = 0x20000;
constexpr uint32_t F_EXTRA_COLORS = 0x1000000;
constexpr uint32_t F_SECOND_UV = 0x2000000;
constexpr uint32_t F_THIRD_UV = 0x40000000;
// Every flag that says a chunk follows (0x2: a light map the client never reads).
constexpr uint32_t CHUNK_FLAGS = F_BSP | 0x2 | F_COLORS | F_LIGHTS | F_PORTAL_BSP | F_DOODADS | F_LIQUID | F_STRIPS
    | F_EXTRA_COLORS | F_SECOND_UV | F_THIRD_UV;

constexpr uint32_t GROUP_INFO_SIZE = 32;        // MOGI
constexpr uint32_t GROUP_INFO_BOX_AT = 0x04;    // MOGI: flags, box, name offset
constexpr uint32_t GROUP_INFO_NAME_AT = 0x1C;
constexpr uint32_t BOX_SIZE = 24;
constexpr uint32_t BSP_NODE_SIZE = 16;          // MOBN: flags, two children, face count, first face, plane distance
constexpr uint16_t BSP_LEAF = 0x4;
constexpr uint16_t BSP_NO_CHILD = 0xFFFF;

constexpr uint32_t VERTEX_SIZE = 12;    // MOVT, MONR
constexpr uint32_t UV_SIZE = 8;         // MOTV
constexpr uint32_t COLOR_SIZE = 4;      // MOCV
constexpr uint32_t BATCH_SIZE = 24;     // MOBA
constexpr uint32_t FACE_SIZE = 2, WIDE_FACE_SIZE = 4;   // MOPY, MPY2
constexpr uint8_t FACE_NO_MATERIAL = 0xFF;
constexpr uint16_t WIDE_FACE_NO_MATERIAL = 0xFFFF;
constexpr uint8_t BATCH_WIDE_MATERIAL = 0x2;   // MOBA: the material is the u16 at 0x0A, where the box ended
constexpr uint32_t MAX_VERTICES = 0x10000;

// MLIQ: four u32 (vertices x, y, tiles x, y), the corner, the material (u16 at 28), the vertices, the tiles.
constexpr uint32_t LIQUID_HEAD_SIZE = 30;
constexpr uint32_t LIQUID_MATERIAL_AT = 28;
constexpr uint32_t LIQUID_VERTEX_SIZE = 8;

uint16_t ReadU16(const uint8_t* p) {
    uint16_t v;
    std::memcpy(&v, p, 2);
    return v;
}

uint32_t ReadU32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

float ReadF(const uint8_t* p) {
    float v;
    std::memcpy(&v, p, 4);
    return v;
}

void WriteU16(uint8_t* p, uint16_t v) { std::memcpy(p, &v, 2); }
void WriteU32(uint8_t* p, uint32_t v) { std::memcpy(p, &v, 4); }

// One chunk's data in the buffer walked; data is null for a chunk the file lacks.
struct Span {
    const uint8_t* data = nullptr;
    uint32_t size = 0;
    explicit operator bool() const { return data != nullptr; }
};

struct Chunk {
    uint32_t tag;
    Span span;
};

// The chunks of [data, data + size) in file order; `cut` when one runs past the end.
std::vector<Chunk> Walk(const uint8_t* data, size_t size, bool* cut = nullptr) {
    std::vector<Chunk> out;
    size_t at = 0;
    while (at + 8 <= size) {
        uint32_t chunkSize = ReadU32(data + at + 4);
        if (chunkSize > size - at - 8) {
            if (cut) {
                *cut = true;
            }
            break;
        }
        out.push_back({ ReadU32(data + at), { data + at + 8, chunkSize } });
        at += 8 + static_cast<size_t>(chunkSize);
    }
    return out;
}

// The last chunk of a tag (a tag seen again replaces the one before), or an empty span.
Span Last(const std::vector<Chunk>& chunks, uint32_t tag) {
    Span found;
    for (const Chunk& c : chunks) {
        if (c.tag == tag) {
            found = c.span;
        }
    }
    return found;
}

void AppendChunk(std::vector<uint8_t>& out, uint32_t tag, const uint8_t* data, size_t size) {
    size_t at = out.size();
    out.resize(at + 8 + size);
    WriteU32(out.data() + at, tag);
    WriteU32(out.data() + at + 4, static_cast<uint32_t>(size));
    if (size) {
        std::memcpy(out.data() + at + 8, data, size);
    }
}

void AppendChunk(std::vector<uint8_t>& out, uint32_t tag, const std::vector<uint8_t>& data) {
    AppendChunk(out, tag, data.data(), data.size());
}

void AppendChunk(std::vector<uint8_t>& out, uint32_t tag, const Span& span) {
    AppendChunk(out, tag, span.data, span.data ? span.size : 0);
}

std::vector<uint8_t> Copy(const Span& span) {
    return span ? std::vector<uint8_t>(span.data, span.data + span.size) : std::vector<uint8_t>();
}

// A string block of names, each once; offset 0 is the empty name.
class NameTable {
    public:
    NameTable() : m_bytes(1, 0) {}

    uint32_t Add(const std::string& name) {
        if (name.empty()) {
            return 0;
        }
        auto it = this->m_offsets.find(name);
        if (it != this->m_offsets.end()) {
            return it->second;
        }
        uint32_t offset = static_cast<uint32_t>(this->m_bytes.size());
        this->m_bytes.insert(this->m_bytes.end(), name.begin(), name.end());
        this->m_bytes.push_back(0);
        this->m_offsets.emplace(name, offset);
        return offset;
    }

    const std::vector<uint8_t>& Bytes() const { return this->m_bytes; }

    private:
    std::vector<uint8_t> m_bytes;
    std::unordered_map<std::string, uint32_t> m_offsets;
};

// --- Root ------------------------------------------------------------------------------------------------------

const uint32_t CLIENT_ROOT_ORDER[] = { Tag("MVER"), Tag("MOHD"), Tag("MOTX"), Tag("MOMT"), Tag("MOGN"), Tag("MOGI"),
    Tag("MOSB"), Tag("MOPV"), Tag("MOPT"), Tag("MOPR"), Tag("MOVV"), Tag("MOVB"), Tag("MOLT"), Tag("MODS"), Tag("MODN"),
    Tag("MODD"), Tag("MFOG") };
constexpr size_t CLIENT_ROOT_CHUNKS = sizeof(CLIENT_ROOT_ORDER) / sizeof(CLIENT_ROOT_ORDER[0]);

// The stock shader a later shader's family draws by (wxl-modern-wmo limits/Shaders.hpp): two-layer ones by the
// composite on the unified path (the classic path has none), the env-metal ones by env metal, the rest diffuse.
uint32_t StockFamily(uint32_t shader, bool unified) {
    switch (shader) {
        case 7:    // TwoLayerEnvMetal
        case 11:   // MaskedEnvMetal
        case 12:   // EnvMetalEmissive
        case 17:   // AdditiveMaskedEnvMetal
            return 5;
        case 13:   // TwoLayerDiffuseOpaque
            return unified ? 6 : 4;
        case 8:    // TwoLayerTerrain
        case 15:   // TwoLayerDiffuseEmissive
        case 18:   // TwoLayerDiffuseMod2x
        case 19:   // TwoLayerDiffuseMod2xNA
        case 20:   // TwoLayerDiffuseAlpha
            return unified ? 6 : 0;
        default:   // DiffuseEmissive, the windows, DiffuseTerrain, Lod, Parallax, the four-layer one, later ids
            return 0;
    }
}

// MOMT with shaders the client lacks mapped, and (no MOTX) texture FileDataIDs replaced by offsets into `names`.
std::vector<uint8_t> RebuildMaterials(const Span& momt, bool unified, bool byId, const NameOf& nameOf, NameTable& names) {
    std::vector<uint8_t> out = Copy(momt);
    out.resize(out.size() / MATERIAL_SIZE * MATERIAL_SIZE);
    for (size_t at = 0; at < out.size(); at += MATERIAL_SIZE) {
        uint8_t* m = out.data() + at;
        uint32_t shader = ReadU32(m + MATERIAL_SHADER_AT);
        if (shader >= STOCK_SHADERS) {
            WriteU32(m + MATERIAL_SHADER_AT, StockFamily(shader, unified));
        }
        if (!byId) {
            continue;
        }
        for (size_t slot = 0; slot < 2; slot++) {
            uint32_t id = ReadU32(m + MATERIAL_TEXTURE_AT[slot]);
            WriteU32(m + MATERIAL_TEXTURE_AT[slot], names.Add(id ? nameOf(id, "blp") : std::string()));
        }
        WriteU32(m + MATERIAL_TEXTURE_AT[2], 0);   // the client reads no third texture
    }
    return out;
}

// MODD with its name indices made offsets into MODN: MODI's FileDataIDs named when the root has MODI, the empty
// name for every doodad when it names none.
void RebuildDoodads(const Span& modd, const Span& modn, const Span& modi, const NameOf& nameOf,
    std::vector<uint8_t>& doodads, std::vector<uint8_t>& doodadNames) {
    doodads = Copy(modd);
    doodads.resize(doodads.size() / DOODAD_SIZE * DOODAD_SIZE);
    if (modn && !modi) {
        doodadNames = Copy(modn);
        return;
    }
    NameTable names;
    uint32_t ids = modi ? modi.size / 4 : 0;
    for (size_t at = 0; at < doodads.size(); at += DOODAD_SIZE) {
        uint32_t word = ReadU32(doodads.data() + at);
        uint32_t index = word & DOODAD_NAME_MASK;
        uint32_t id = index < ids ? ReadU32(modi.data + 4 * index) : 0;
        uint32_t offset = names.Add(id ? nameOf(id, "m2") : std::string());
        WriteU32(doodads.data() + at, (word & ~DOODAD_NAME_MASK) | (offset & DOODAD_NAME_MASK));
    }
    doodadNames = names.Bytes();
}

// MOSB: the file's name when it gives one, else MOSI's FileDataID named, else none (four zero bytes).
std::vector<uint8_t> RebuildSkybox(const Span& mosb, const Span& mosi, const NameOf& nameOf) {
    if (mosb && mosb.size && mosb.data[0]) {
        return Copy(mosb);
    }
    uint32_t id = mosi && mosi.size >= 4 ? ReadU32(mosi.data) : 0;
    std::vector<uint8_t> out;
    if (id) {
        std::string name = nameOf(id, "m2");
        out.assign(name.begin(), name.end());
    }
    out.resize((out.size() + 4) & ~size_t(3), 0);
    return out;
}

// --- Group -----------------------------------------------------------------------------------------------------

// The sub-chunks the client reads, the texture coordinate and colour sets in file order.
struct GroupChunks {
    Span mopy, mpy2, movi, movx, movt, monr, moba, molr, modr, mobn, mobr, mliq, mpbv, mpbp, mpbi, mpbg;
    Span motv[2];
    uint32_t motvCount = 0;
    Span mocv[2];
    uint32_t mocvCount = 0;
};

GroupChunks IndexGroup(const std::vector<Chunk>& sub) {
    GroupChunks g;
    const std::pair<uint32_t, Span GroupChunks::*> slots[] = { { Tag("MOPY"), &GroupChunks::mopy },
        { Tag("MPY2"), &GroupChunks::mpy2 }, { Tag("MOVI"), &GroupChunks::movi }, { Tag("MOVX"), &GroupChunks::movx },
        { Tag("MOVT"), &GroupChunks::movt }, { Tag("MONR"), &GroupChunks::monr }, { Tag("MOBA"), &GroupChunks::moba },
        { Tag("MOLR"), &GroupChunks::molr }, { Tag("MODR"), &GroupChunks::modr }, { Tag("MOBN"), &GroupChunks::mobn },
        { Tag("MOBR"), &GroupChunks::mobr }, { Tag("MLIQ"), &GroupChunks::mliq }, { Tag("MPBV"), &GroupChunks::mpbv },
        { Tag("MPBP"), &GroupChunks::mpbp }, { Tag("MPBI"), &GroupChunks::mpbi }, { Tag("MPBG"), &GroupChunks::mpbg } };
    for (const Chunk& c : sub) {
        if (c.tag == Tag("MOTV") && g.motvCount < 2) {
            g.motv[g.motvCount++] = c.span;
        } else if (c.tag == Tag("MOCV") && g.mocvCount < 2) {
            g.mocv[g.mocvCount++] = c.span;
        }
        for (const auto& slot : slots) {
            if (c.tag == slot.first) {
                g.*slot.second = c.span;
            }
        }
    }
    return g;
}

// A group file's MOGP: its fixed header and its sub-chunks, `cut` when the last runs past the file.
struct GroupFile {
    std::vector<uint8_t> header;
    std::vector<Chunk> sub;
    bool cut = false;
};

// The group as the client reads it (CMapObjGroup::Create): MVER, then MOGP's header 20 bytes in and its sub-chunks
// from there to the end of the file, whatever size MOGP gives itself. Tools that wrote files the client reads today
// give it the header's size alone, or more than the file holds. False without MVER, MOGP and a whole header.
bool ReadGroupFile(const uint8_t* file, size_t size, GroupFile& out) {
    if (size < GROUP_AT + GROUP_HEADER_SIZE || ReadU32(file) != Tag("MVER") || ReadU32(file + GROUP_AT - 8) != Tag("MOGP")) {
        return false;
    }
    const uint8_t* header = file + GROUP_AT;
    out.header.assign(header, header + GROUP_HEADER_SIZE);
    out.sub = Walk(header + GROUP_HEADER_SIZE, size - GROUP_AT - GROUP_HEADER_SIZE, &out.cut);
    return true;
}

// The sub-chunks the client reads after the six it always reads, in its order, for a group's flags.
std::vector<uint32_t> ClientGroupOrder(uint32_t flags) {
    std::vector<uint32_t> order = { Tag("MOPY"), Tag("MOVI"), Tag("MOVT"), Tag("MONR"), Tag("MOTV"), Tag("MOBA") };
    const std::pair<uint32_t, std::vector<uint32_t>> optional[] = { { F_LIGHTS, { Tag("MOLR") } },
        { F_DOODADS, { Tag("MODR") } }, { F_BSP, { Tag("MOBN"), Tag("MOBR") } },
        { F_PORTAL_BSP, { Tag("MPBV"), Tag("MPBP"), Tag("MPBI"), Tag("MPBG") } }, { F_COLORS, { Tag("MOCV") } },
        { F_LIQUID, { Tag("MLIQ") } }, { F_STRIPS, { Tag("MORI"), Tag("MORB") } }, { F_SECOND_UV, { Tag("MOTV") } },
        { F_EXTRA_COLORS, { Tag("MOCV") } } };
    for (const auto& entry : optional) {
        if (flags & entry.first) {
            order.insert(order.end(), entry.second.begin(), entry.second.end());
        }
    }
    return order;
}

// The rebuild of one group: what it keeps, and why it gives up (null: it does not).
struct GroupBuild {
    const RootFacts& root;
    GroupFile file;
    GroupChunks chunks;
    uint32_t flags = 0;
    uint32_t vertices = 0;
    std::vector<uint8_t> faces, indices, batches;
    const char* refusal = nullptr;

    bool Refuse(const char* why) {
        this->refusal = why;
        return false;
    }

    bool Faces();
    bool Indices();
    bool Batches();
    std::vector<uint8_t> Stream(const Span& span, uint32_t recordSize) const;
    bool LiquidFits(const Span& mliq) const;
    void Optional(std::vector<uint8_t>& body);
    void Liquid(std::vector<uint8_t>& body);
};

// MOPY as it is, or MPY2 narrowed: the flags' low byte (the client's), the material as a byte (none when past the root's).
bool GroupBuild::Faces() {
    if (this->chunks.mopy) {
        this->faces = Copy(this->chunks.mopy);
        return true;
    }
    const Span& wide = this->chunks.mpy2;
    uint32_t count = wide ? wide.size / WIDE_FACE_SIZE : 0;
    this->faces.resize(static_cast<size_t>(count) * FACE_SIZE);
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t* p = wide.data + i * WIDE_FACE_SIZE;
        uint16_t material = ReadU16(p + 2);
        uint8_t narrow = FACE_NO_MATERIAL;
        if (material != WIDE_FACE_NO_MATERIAL && material < this->root.materials) {
            if (material >= FACE_NO_MATERIAL) {
                return this->Refuse("a face's material is past what MOPY holds");
            }
            narrow = static_cast<uint8_t>(material);
        }
        this->faces[i * FACE_SIZE] = p[0];
        this->faces[i * FACE_SIZE + 1] = narrow;
    }
    return true;
}

// MOVI as it is, or MOVX narrowed to 16 bits.
bool GroupBuild::Indices() {
    if (this->chunks.movi) {
        this->indices = Copy(this->chunks.movi);
        return true;
    }
    const Span& wide = this->chunks.movx;
    uint32_t count = wide ? wide.size / 4 : 0;
    this->indices.resize(static_cast<size_t>(count) * 2);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t index = ReadU32(wide.data + 4 * i);
        if (index > 0xFFFF) {
            return this->Refuse("32-bit indices (MOVX) past 65535");
        }
        WriteU16(this->indices.data() + 2 * i, static_cast<uint16_t>(index));
    }
    return true;
}

// The box of the vertices a batch's indices draw, rounded outwards to the client's int16, written at its start;
// the group's box when its indices name none.
void WriteBatchBox(uint8_t* batch, const std::vector<uint8_t>& indices, const Span& movt, uint32_t vertices,
    const std::vector<uint8_t>& header) {
    uint32_t start = ReadU32(batch + 0x0C);
    uint32_t count = ReadU16(batch + 0x10);
    uint32_t indexCount = static_cast<uint32_t>(indices.size() / 2);
    float lo[3], hi[3];
    bool any = false;
    for (uint32_t i = start; count && start < indexCount && i < indexCount && i - start < count; i++) {
        uint32_t v = ReadU16(indices.data() + 2 * i);
        if (v >= vertices) {
            continue;
        }
        for (int k = 0; k < 3; k++) {
            float c = ReadF(movt.data + VERTEX_SIZE * v + 4 * k);
            lo[k] = any ? std::min(lo[k], c) : c;
            hi[k] = any ? std::max(hi[k], c) : c;
        }
        any = true;
    }
    for (int k = 0; !any && k < 3; k++) {
        lo[k] = ReadF(header.data() + GROUP_BOX_AT + 4 * k);
        hi[k] = ReadF(header.data() + GROUP_BOX_AT + 12 + 4 * k);
    }
    for (int k = 0; k < 3; k++) {
        float down = std::max(-32768.0f, std::min(32767.0f, std::floor(lo[k])));
        float up = std::max(-32768.0f, std::min(32767.0f, std::ceil(hi[k])));
        WriteU16(batch + 2 * k, static_cast<uint16_t>(static_cast<int16_t>(down)));
        WriteU16(batch + 6 + 2 * k, static_cast<uint16_t>(static_cast<int16_t>(up)));
    }
}

// MOBA with each wide batch given its material in the client's byte (the first when past the root's) and a box.
// An unreachable group draws no batch.
bool GroupBuild::Batches() {
    if (this->flags & F_UNREACHABLE) {
        std::memset(this->file.header.data() + GROUP_BATCH_COUNTS_AT, 0, 6);
        return true;
    }
    this->batches = Copy(this->chunks.moba);
    this->batches.resize(this->batches.size() / BATCH_SIZE * BATCH_SIZE);
    for (size_t at = 0; at < this->batches.size(); at += BATCH_SIZE) {
        uint8_t* b = this->batches.data() + at;
        if (!(b[0x16] & BATCH_WIDE_MATERIAL)) {
            continue;
        }
        uint32_t material = ReadU16(b + 0x0A);
        if (material >= this->root.materials) {
            material = 0;
        }
        if (material > 0xFF) {
            return this->Refuse("a batch's material is past what MOBA's byte holds");
        }
        WriteBatchBox(b, this->indices, this->chunks.movt, this->vertices, this->file.header);
        b[0x17] = static_cast<uint8_t>(material);
        b[0x16] &= static_cast<uint8_t>(~BATCH_WIDE_MATERIAL);
    }
    return true;
}

// A per-vertex stream as long as the vertices: cut, or padded with zeros.
std::vector<uint8_t> GroupBuild::Stream(const Span& span, uint32_t recordSize) const {
    std::vector<uint8_t> out = Copy(span);
    out.resize(static_cast<size_t>(this->vertices) * recordSize, 0);
    return out;
}

// Whether MLIQ holds its head, its vertices and its tiles, without wrapping, and names a material of the root.
bool GroupBuild::LiquidFits(const Span& mliq) const {
    if (!mliq || mliq.size < LIQUID_HEAD_SIZE) {
        return false;
    }
    uint64_t room = mliq.size - LIQUID_HEAD_SIZE;
    uint64_t vertices = uint64_t(ReadU32(mliq.data)) * ReadU32(mliq.data + 4);
    uint64_t tiles = uint64_t(ReadU32(mliq.data + 8)) * ReadU32(mliq.data + 12);
    return vertices <= room / LIQUID_VERTEX_SIZE && tiles <= room - vertices * LIQUID_VERTEX_SIZE
        && ReadU16(mliq.data + LIQUID_MATERIAL_AT) < this->root.materials;
}

// MLIQ exactly as long as its head, vertices and tiles (the client reads on from where they end), or left out.
void GroupBuild::Liquid(std::vector<uint8_t>& body) {
    const Span& mliq = this->chunks.mliq;
    if (!this->LiquidFits(mliq)) {
        this->flags &= ~F_LIQUID;
        WriteU32(this->file.header.data() + GROUP_LIQUID_AT, this->root.clientLiquids ? 0 : GROUP_NO_LIQUID);
        return;
    }
    uint64_t vertices = uint64_t(ReadU32(mliq.data)) * ReadU32(mliq.data + 4);
    uint64_t tiles = uint64_t(ReadU32(mliq.data + 8)) * ReadU32(mliq.data + 12);
    AppendChunk(body, Tag("MLIQ"), mliq.data, static_cast<size_t>(LIQUID_HEAD_SIZE + vertices * LIQUID_VERTEX_SIZE + tiles));
}

// The optional sub-chunks in the client's order, each flag without its chunk cleared.
void GroupBuild::Optional(std::vector<uint8_t>& body) {
    const GroupChunks& c = this->chunks;
    auto keep = [&](uint32_t flag, bool present) {
        if (!present) {
            this->flags &= ~flag;
        }
        return (this->flags & flag) != 0;
    };
    if (keep(F_LIGHTS, bool(c.molr))) {
        AppendChunk(body, Tag("MOLR"), c.molr);
    }
    std::vector<uint8_t> doodads;
    for (uint32_t at = 0; c.modr && at + 2 <= c.modr.size; at += 2) {
        if (ReadU16(c.modr.data + at) < this->root.doodads) {
            doodads.insert(doodads.end(), c.modr.data + at, c.modr.data + at + 2);
        }
    }
    if (keep(F_DOODADS, !doodads.empty())) {
        AppendChunk(body, Tag("MODR"), doodads);
    }
    AppendChunk(body, Tag("MOBN"), c.mobn);
    AppendChunk(body, Tag("MOBR"), c.mobr);
    if (keep(F_PORTAL_BSP, c.mpbv && c.mpbp && c.mpbi && c.mpbg)) {
        AppendChunk(body, Tag("MPBV"), c.mpbv);
        AppendChunk(body, Tag("MPBP"), c.mpbp);
        AppendChunk(body, Tag("MPBI"), c.mpbi);
        AppendChunk(body, Tag("MPBG"), c.mpbg);
    }
    if (keep(F_COLORS, c.mocvCount > 0)) {
        AppendChunk(body, Tag("MOCV"), this->Stream(c.mocv[0], COLOR_SIZE));
    }
    if (this->flags & F_LIQUID) {
        this->Liquid(body);
    }
    this->flags &= ~(F_STRIPS | F_THIRD_UV);
    if (keep(F_SECOND_UV, c.motvCount > 1)) {
        AppendChunk(body, Tag("MOTV"), this->Stream(c.motv[1], UV_SIZE));
    }
    uint32_t extra = (this->flags & F_COLORS) ? 1 : 0;
    if (keep(F_EXTRA_COLORS, c.mocvCount > extra)) {
        AppendChunk(body, Tag("MOCV"), this->Stream(c.mocv[extra], COLOR_SIZE));
    }
}

}

// --- Public ----------------------------------------------------------------------------------------------------

bool IsClientRoot(const uint8_t* file, size_t size) {
    bool cut = false;
    std::vector<Chunk> chunks = Walk(file, size, &cut);
    if (cut || chunks.size() < CLIENT_ROOT_CHUNKS) {
        return false;
    }
    for (size_t i = 0; i < CLIENT_ROOT_CHUNKS; i++) {
        if (chunks[i].tag != CLIENT_ROOT_ORDER[i]) {
            return false;
        }
    }
    return !Last(chunks, Tag("GFID")) && !Last(chunks, Tag("MODI"));
}

bool RebuildRoot(const uint8_t* file, size_t size, const NameOf& nameOf, std::vector<uint8_t>& out, std::string& error) {
    std::vector<Chunk> chunks = Walk(file, size);
    Span mohd = Last(chunks, Tag("MOHD"));
    if (!mohd || mohd.size < HEADER_SIZE) {
        error = "no whole MOHD";
        return false;
    }
    if (Last(chunks, Tag("MOGI")).size / GROUP_INFO_SIZE > MAX_GROUPS) {
        error = "more groups than the client holds";
        return false;
    }
    auto get = [&](const char (&tag)[5]) { return Last(chunks, Tag(tag)); };
    Span motx = get("MOTX");
    bool unified = (ReadU16(mohd.data + HEADER_FLAGS_AT) & HEADER_UNIFIED) != 0;
    NameTable textures;
    std::vector<uint8_t> materials = RebuildMaterials(get("MOMT"), unified, !motx, nameOf, textures);
    std::vector<uint8_t> doodads, doodadNames;
    RebuildDoodads(get("MODD"), get("MODN"), get("MODI"), nameOf, doodads, doodadNames);
    const uint32_t version[] = { VERSION };

    out.clear();
    AppendChunk(out, Tag("MVER"), reinterpret_cast<const uint8_t*>(version), 4);
    AppendChunk(out, Tag("MOHD"), mohd.data, HEADER_SIZE);
    AppendChunk(out, Tag("MOTX"), motx ? Copy(motx) : textures.Bytes());
    AppendChunk(out, Tag("MOMT"), materials);
    AppendChunk(out, Tag("MOGN"), get("MOGN"));
    AppendChunk(out, Tag("MOGI"), get("MOGI"));
    AppendChunk(out, Tag("MOSB"), RebuildSkybox(get("MOSB"), get("MOSI"), nameOf));
    for (uint32_t tag : { Tag("MOPV"), Tag("MOPT"), Tag("MOPR"), Tag("MOVV"), Tag("MOVB"), Tag("MOLT"), Tag("MODS") }) {
        AppendChunk(out, tag, Last(chunks, tag));
    }
    AppendChunk(out, Tag("MODN"), doodadNames);
    AppendChunk(out, Tag("MODD"), doodads);
    AppendChunk(out, Tag("MFOG"), get("MFOG"));
    if (Span mcvp = get("MCVP")) {
        AppendChunk(out, Tag("MCVP"), mcvp);
    }
    if (Span gfid = get("GFID")) {
        AppendChunk(out, Tag("GFID"), gfid);
    }
    AppendChunk(out, TAG_REBUILT, nullptr, 0);
    return true;
}

std::vector<uint8_t> EmptyRoot() {
    const uint32_t version[] = { VERSION };
    std::vector<uint8_t> file;
    AppendChunk(file, Tag("MVER"), reinterpret_cast<const uint8_t*>(version), 4);
    AppendChunk(file, Tag("MOHD"), std::vector<uint8_t>(HEADER_SIZE, 0));
    std::vector<uint8_t> out;
    std::string error;
    RebuildRoot(file.data(), file.size(), [](uint32_t, const char*) { return std::string(); }, out, error);
    return out;
}

bool IsRebuiltRoot(const uint8_t* root, size_t size) {
    return bool(Last(Walk(root, size), TAG_REBUILT));
}

uint32_t GroupFileDataId(const uint8_t* root, size_t size, uint32_t index) {
    Span gfid = Last(Walk(root, size), Tag("GFID"));
    if (!gfid || index >= gfid.size / 4) {
        return 0;
    }
    return ReadU32(gfid.data + 4 * index);
}

bool IsClientGroup(const uint8_t* file, size_t size) {
    GroupFile group;
    if (!ReadGroupFile(file, size, group)) {
        return false;
    }
    std::vector<uint32_t> order = ClientGroupOrder(ReadU32(group.header.data() + GROUP_FLAGS_AT));
    if (group.sub.size() < order.size()) {
        return false;
    }
    for (size_t i = 0; i < order.size(); i++) {
        if (group.sub[i].tag != order[i]) {
            return false;
        }
    }
    return true;
}

bool RebuildGroup(const uint8_t* file, size_t size, const RootFacts& root, std::vector<uint8_t>& out, std::string& reason) {
    GroupBuild build{ root };
    bool ok = ReadGroupFile(file, size, build.file) || build.Refuse("no MVER, MOGP and a whole MOGP header");
    ok = ok && (!build.file.cut || build.Refuse("a sub-chunk runs past the file"));
    if (ok) {
        build.chunks = IndexGroup(build.file.sub);
        build.flags = ReadU32(build.file.header.data() + GROUP_FLAGS_AT);
        build.vertices = build.chunks.movt ? build.chunks.movt.size / VERTEX_SIZE : 0;
    }
    ok = ok && ((build.chunks.mobn && build.chunks.mobr) || build.Refuse("no BSP tree (MOBN, MOBR)"));
    ok = ok && (build.vertices <= MAX_VERTICES || build.Refuse("more vertices than 16-bit indices reach"));
    ok = ok && build.Faces() && build.Indices() && build.Batches();
    if (!ok) {
        reason = build.refusal;
        return false;
    }
    build.flags |= F_BSP;

    std::vector<uint8_t> body;
    AppendChunk(body, Tag("MOPY"), build.faces);
    AppendChunk(body, Tag("MOVI"), build.indices);
    AppendChunk(body, Tag("MOVT"), build.Stream(build.chunks.movt, VERTEX_SIZE));
    AppendChunk(body, Tag("MONR"), build.Stream(build.chunks.monr, VERTEX_SIZE));
    AppendChunk(body, Tag("MOTV"), build.Stream(build.chunks.motv[0], UV_SIZE));
    AppendChunk(body, Tag("MOBA"), build.batches);
    build.Optional(body);
    WriteU32(build.file.header.data() + GROUP_FLAGS_AT, build.flags);

    std::vector<uint8_t> mogp = build.file.header;
    mogp.insert(mogp.end(), body.begin(), body.end());
    const uint32_t version[] = { VERSION };
    out.clear();
    AppendChunk(out, Tag("MVER"), reinterpret_cast<const uint8_t*>(version), 4);
    AppendChunk(out, Tag("MOGP"), mogp);
    return true;
}

std::vector<uint8_t> EmptyGroup(const uint8_t* groupInfo, bool clientLiquids) {
    std::vector<uint8_t> header(GROUP_HEADER_SIZE, 0);
    WriteU32(header.data(), ReadU32(groupInfo + GROUP_INFO_NAME_AT));
    WriteU32(header.data() + GROUP_FLAGS_AT, (ReadU32(groupInfo) & ~CHUNK_FLAGS) | F_UNREACHABLE | F_BSP);
    std::memcpy(header.data() + GROUP_BOX_AT, groupInfo + GROUP_INFO_BOX_AT, BOX_SIZE);
    WriteU32(header.data() + GROUP_LIQUID_AT, clientLiquids ? 0 : GROUP_NO_LIQUID);

    std::vector<uint8_t> leaf(BSP_NODE_SIZE, 0);
    WriteU16(leaf.data(), BSP_LEAF);
    WriteU16(leaf.data() + 2, BSP_NO_CHILD);
    WriteU16(leaf.data() + 4, BSP_NO_CHILD);

    std::vector<uint8_t> mogp = header;
    for (uint32_t tag : { Tag("MOPY"), Tag("MOVI"), Tag("MOVT"), Tag("MONR"), Tag("MOTV"), Tag("MOBA") }) {
        AppendChunk(mogp, tag, nullptr, 0);
    }
    AppendChunk(mogp, Tag("MOBN"), leaf);
    AppendChunk(mogp, Tag("MOBR"), nullptr, 0);

    const uint32_t version[] = { VERSION };
    std::vector<uint8_t> out;
    AppendChunk(out, Tag("MVER"), reinterpret_cast<const uint8_t*>(version), 4);
    AppendChunk(out, Tag("MOGP"), mogp);
    return out;
}

}
