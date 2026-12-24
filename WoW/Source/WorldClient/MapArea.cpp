#include "MapArea.h"
#include "WoW/Source/WorldClient/WorldConstants.h"
#include <cstring>
#include "Engine/Source/Services/AsyncFile.h"
#include "Engine/Source/Storm/H/storm.h"
#include "Engine/Source/Tempest/CiRect.h"
#include "Engine/Source/Tempest/CImVector.h"
#include "Engine/Source/Services/Texture.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "WoW/Source/WorldClient/CMapBaseObjLink.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapChunk.h"
#include "WoW/Source/WorldClient/MapRenderChunk.h"
#include "WoW/Source/WorldClient/Types.h"
#include "WoW/Source/WorldClient/World.h"
#include <cmath>
#include "Engine/Source/Tempest/CMath.h"
#include "WoW/Source/WorldClient/CChunkLiquid.h"
#include "WarcraftXL/Seams.h"
#include "WarcraftXL/FrameBreakdown.h"
#include <vector>
#if defined(WOWDECOMP_ARCH_64)
#include "Engine/Source/Model2/M2WorkPool.h"
#include "WoW/Source/WorldClient/SortTable.h"
#include <xmmintrin.h>
#endif

void CMapArea::Destroy() {
}

// VERIFY: 2c619432 manual
// OFFSET: 0x005EEB70
void CMapArea::Initialize() {
}

// VERIFY: 28aeb8e8 auto
// OFFSET: 0x007C2FF0
void CMapArea::FreeAsyncObject(CAsyncObject* object) {
    void* buffer = object->m_buffer;
    uint32_t size = object->m_size;
    AsyncFileReadDestroyObject(object);
    CMapArea::FreeAsyncLoadBuffer(buffer, size);
}

// VERIFY: ed92c35f auto
// OFFSET: 0x007C35D0
void CMapArea::PurgeChunk(CMapChunk* chunk) {
    chunk->Purge();
    CMap::FreeChunk(chunk);
}

// VERIFY: 3489b6fa manual
// OFFSET: 0x007C35F0
void CMapArea::Purge() {
    if (this->m_asyncObject) {
        if (!AsyncFile::Cancel(this->m_asyncObject, CMapArea::FreeAsyncObject)) {
            this->m_fileBuffer = nullptr;
        }

        this->m_asyncObject = nullptr;
        this->m_file = nullptr;
    }

    for (CMapBaseObjLink* link = this->m_chunkLinkList.Head(); link;) {
        CMapChunk* chunk = static_cast<CMapChunk*>(link->m_owner);
        CMapBaseObjLink* next = this->m_chunkLinkList.Next(link);
        this->m_mapChunks[MAP_CHUNKS_PER_AREA_AXIS * chunk->m_aIndex.y + chunk->m_aIndex.x] = nullptr;
        this->m_chunkInfo[MAP_CHUNKS_PER_AREA_AXIS * chunk->m_aIndex.y + chunk->m_aIndex.x].m_flags = 0;
        CMap::FreeBaseObjLink(link);
        chunk->Purge();
        CMap::FreeChunk(chunk);
        link = next;
    }

    for (uint32_t i = 0; i < this->m_textures.m_count; i++) {
        if (this->m_textures.m_data[i].m_texture) {
            HandleClose(reinterpret_cast<HOBJECT>(this->m_textures.m_data[i].m_texture));
        }
    }

    this->m_textures.m_count = 0;

    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link;) {
        CMapBaseObjLink* next = this->m_parentLinkList.Next(link);
        CMap::FreeBaseObjLink(link);
        link = next;
    }
}

// VERIFY: bafcd5df auto
// OFFSET: 0x007D6690
bool CWorldScene::InsideFrustumRect(CiRect* rect) {
    return rect->minX <= CWorldScene::s_frustumChunkRect.maxX && rect->minY <= CWorldScene::s_frustumChunkRect.maxY && rect->maxX >= CWorldScene::s_frustumChunkRect.minX && rect->maxY >= CWorldScene::s_frustumChunkRect.minY;
}

// VERIFY: 8d38ed01 manual
// OFFSET: 0x007D6810
void CMapArea::BatchChunks(const C2iVector& pos) {
    int32_t index = MAP_CHUNKS_PER_AREA_AXIS * pos.y + pos.x;

    CMapChunk* chunks[MAP_CHUNKS_PER_BATCH];
    chunks[0] = this->m_mapChunks[index];
    chunks[1] = this->m_mapChunks[index + MAP_CHUNKS_PER_AREA_AXIS];
    chunks[2] = this->m_mapChunks[index + 1];
    chunks[3] = this->m_mapChunks[index + MAP_CHUNKS_PER_AREA_AXIS + 1];

    for (int32_t i = 0; i < MAP_CHUNKS_PER_BATCH; i++) {
        if (!chunks[i]) {
            return;
        }
    }

    CMapChunk* topLeft = chunks[0];
    CMapChunk* bottomLeft = chunks[1];
    CMapChunk* topRight = chunks[2];
    CMapChunk* bottomRight = chunks[3];

    int32_t mergeLeft = CMapChunk::CanMergeChunkLayers(bottomLeft, topLeft);
    int32_t mergeRight = CMapChunk::CanMergeChunkLayers(bottomRight, topRight);
    int32_t mergeTop = CMapChunk::CanMergeChunkLayers(topRight, topLeft);
    int32_t mergeBottom = CMapChunk::CanMergeChunkLayers(bottomRight, bottomLeft);

    int32_t vertical = mergeRight + mergeLeft;
    int32_t horizontal = mergeBottom + mergeTop;

    if (vertical || horizontal) {
        int32_t firstPartner = 2;
        int32_t secondStart = 1;
        int32_t firstMerge = mergeTop;
        int32_t secondMerge = mergeBottom;
        uint8_t orientation = CMapRenderChunk::BATCH_FLAGS::BATCH_PAIR_HORIZONTAL;

        if (vertical > horizontal) {
            firstMerge = mergeLeft;
            firstPartner = 1;
            secondStart = 2;
            secondMerge = mergeRight;
            orientation = CMapRenderChunk::BATCH_FLAGS::BATCH_PAIR_VERTICAL;
        }

        if (firstMerge) {
            CMapRenderChunk* renderChunk = CMap::AllocRenderChunk();
            CMapChunk* partner = chunks[firstPartner];
            topLeft->m_renderChunk = renderChunk;
            renderChunk->AddBatch(topLeft, partner, &topLeft->m_topLeftCoords, orientation);
            partner->m_renderChunk = topLeft->m_renderChunk;
        }

        if (secondMerge) {
            CMapRenderChunk* renderChunk = CMap::AllocRenderChunk();
            CMapChunk* first = chunks[secondStart];
            first->m_renderChunk = renderChunk;
            renderChunk->AddBatch(first, bottomRight, &first->m_topLeftCoords, orientation);
            bottomRight->m_renderChunk = first->m_renderChunk;
        }
    }

    for (int32_t i = 0; i < 4; i++) {
        CMapChunk* chunk = chunks[i];

        if (!chunk->m_renderChunk) {
            chunk->AllocRenderChunkAndBatch();
        }
    }
}

// VERIFY: bb694f33 manual
// OFFSET: 0x007D6980
void CMapArea::LoadTerrainTexture(CMapAreaTexture* areaTexture, int32_t textureId) {
    bool shaders = g_theGxDevicePtr->Caps().m_texTarget[1] && g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Vertex] && g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Pixel];

    uint8_t flags = 0;

    if (this->m_textureFlags) {
        flags = this->m_textureFlags[textureId];
    }

    if ((flags & TEXTURE_FLAG_NO_SPECULAR) || !CMap::enableSpecularTerrain) {
        if (!(flags & TEXTURE_FLAG_NO_SPECULAR) || shaders) {
            areaTexture->m_texture = CMap::LoadTexture(areaTexture->m_textureName);
        } else {
            CImVector color;
            color.b = 0x00;
            color.g = 0x00;
            color.r = 0x00;
            color.a = 0xFF;
            areaTexture->m_texture = TextureCreateSolid(color);
        }
    } else {
        char fileName[256];
        SStrCopy(fileName, areaTexture->m_textureName, STORM_MAX_STR);
        char* ext = SStrChrR(fileName, '.');
        SStrCopy(ext, "_s.blp", STORM_MAX_STR);
        areaTexture->m_texture = CMap::LoadTexture(fileName);
    }
}

// VERIFY: 3fc00f06 manual
// OFFSET: 0x007D6A90
void CMapArea::PurgeChunks(CiRect* chunkRect) {
    int32_t minY = chunkRect->minY - this->m_tileChunkIndex.y;
    int32_t minX = chunkRect->minX - this->m_tileChunkIndex.x;
    int32_t maxY = chunkRect->maxY - this->m_tileChunkIndex.y;
    int32_t maxX = chunkRect->maxX - this->m_tileChunkIndex.x;

    for (int32_t y = minY; y <= maxY; y++) {
        for (int32_t x = minX; x <= maxX; x++) {
            CMapChunk* chunk = this->m_mapChunks[MAP_CHUNKS_PER_AREA_AXIS * y + x];

            if (chunk) {
                this->m_mapChunks[MAP_CHUNKS_PER_AREA_AXIS * y + x] = nullptr;
                CMap::FreeBaseObjLink(chunk->m_parentLinkList.Head());
                CMapArea::PurgeChunk(chunk);
            }
        }
    }
}

// VERIFY: 4696cf2f manual
// OFFSET: 0x007D6B30
CMapChunk* CMapArea::PrepareChunk(int32_t chunkX, int32_t chunkY) {
    wxl::seam::MapArea::PrepareChunk::Before(this, chunkX, chunkY);
    int32_t index = chunkX + MAP_CHUNKS_PER_AREA_AXIS * chunkY;

    bool firstUse = true;

    if (this->m_chunkInfo[index].m_flags & SMChunkInfo::F_PREPARED) {
        firstUse = false;
    }

    this->m_chunkInfo[index].m_flags |= SMChunkInfo::F_PREPARED;

    CMapChunk* chunk = CMap::AllocMapChunk();
    CMapBaseObjLink* link = CMap::AllocBaseObjLink(chunk);
    link->m_ref = this;
    this->m_chunkLinkList.LinkToTail(link);

    chunk->m_aIndex.x = chunkX;
    chunk->m_flags = MAPOBJ_FLAG_NONE;
    chunk->m_aIndex.y = chunkY;
    chunk->m_cOffset.x = chunkX + this->m_tileChunkIndex.x;
    chunk->m_cOffset.y = chunkY + this->m_tileChunkIndex.y;
    chunk->m_sOffset.x = 8 * (chunkX + this->m_tileChunkIndex.x);
    chunk->m_sOffset.y = 8 * (chunkY + this->m_tileChunkIndex.y);
    chunk->Create(reinterpret_cast<SIffChunk*>(static_cast<uint8_t*>(this->m_fileBuffer) + this->m_chunkInfo[index].m_offset), firstUse);

    wxl::seam::MapArea::PrepareChunk::After(this, chunkX, chunkY);
    return chunk;
}

#if defined(WOWDECOMP_ARCH_64)
// Not in the original (x64 only): testing the ground pieces near the view against it, spread over
// the helper threads. At long view distances that is thousands of pieces a frame, each in its own
// spot in memory, which made it one of the main thread's bigger costs. CMapArea::Update only lists
// the blocks while CMap::PreUpdateAreas runs; Finish tests them all at once on the helper threads
// (the tests only read the pieces and the view, and each piece's own distance is written by one
// thread), then offers the visible pieces to the scene on the main thread, in the order the original
// does. WXL_GROUND_JOBS=0 turns this off.
namespace MapGroundJobs {
    bool s_deferring = false;
    std::vector<CMapChunk*> s_chunks;
    std::vector<Block> s_blocks;

    namespace {
        enum : uint8_t { kChunkVisible = 1, kWaterMaybe = 2 };
        std::vector<uint8_t> s_flags;
        std::vector<C3Vector> s_corners;
        std::vector<int8_t> s_bucket;   // the distance slice a visible piece joins (-1: too far)
        uint32_t s_mxcsr = 0;           // the main thread's rounding, so the slices match its own
        uint32_t s_chunkCount = 0;

        // CWorldScene::AddMapChunkToRenderList's slice, without the linking.
        int8_t BucketOf(const C3Vector& pos) {
            int32_t bucket = 0;
            float distance = pos.y * CWorldScene::camPlaneXY.n.y + pos.z * CWorldScene::camPlaneXY.n.z + pos.x * CWorldScene::camPlaneXY.n.x + CWorldScene::camPlaneXY.d;
            if (distance <= 0.0f || (bucket = CMath::fint_(distance * CBDIVISOR - 0.5f)) < 64) {
                return static_cast<int8_t>(bucket);
            }
            return -1;
        }

        // One slice: links its visible pieces in the same order the main thread would have. Each
        // slice's list and the links of its own pieces are touched by this job alone.
        void LinkSlice(uint32_t slice, void*) {
            auto& list = CWorldScene::sortTable.m_table[slice].m_mapChunkList;
            const int8_t want = static_cast<int8_t>(slice);
            for (uint32_t k = 0; k < s_chunkCount; k++) {
                if ((s_flags[k] & kChunkVisible) && s_bucket[k] == want) {
                    list.LinkToTail(s_chunks[k]);
                }
            }
        }

        bool Enabled() {
            static int s_enabled = -1;
            if (s_enabled < 0) {
                char value[8];
                size_t got = 0;
                s_enabled = !(getenv_s(&got, value, sizeof(value), "WXL_GROUND_JOBS") == 0 && got > 0 && value[0] == '0');
            }
            return s_enabled != 0;
        }

        // The tests of CWorldScene::AddMapChunk and the start of CMapChunk::CullAndBucketChunk, for
        // one block; nothing is linked into the scene here.
        void TestBlock(uint32_t blockIndex, void*) {
            const uint32_t savedCsr = _mm_getcsr();
            _mm_setcsr(s_mxcsr);
            struct RestoreCsr { uint32_t v; ~RestoreCsr() { _mm_setcsr(v); } } restore{ savedCsr };
            const Block& block = s_blocks[blockIndex];
            CAaBox blockBox;
            bool haveBox = false;

            for (uint32_t i = 0; i < block.count; i++) {
                CMapChunk* chunk = s_chunks[block.first + i];
                const CAaBox* boxes[2] = { &chunk->m_bbox, &chunk->m_liquidBounds };
                for (const CAaBox* box : boxes) {
                    if (box == &chunk->m_liquidBounds && box->t.x < box->b.x) {
                        continue;
                    }
                    if (!haveBox) {
                        blockBox = *box;
                        haveBox = true;
                    } else {
                        blockBox.b.Minimize(box->b);
                        blockBox.t.Maximize(box->t);
                    }
                }
            }

            if (haveBox && CWorldScene::FrustumCull(&blockBox)) {
                for (uint32_t i = 0; i < block.count; i++) {
                    s_flags[block.first + i] = 0;
                }
                return;
            }

            for (uint32_t i = 0; i < block.count; i++) {
                CMapChunk* chunk = s_chunks[block.first + i];
                uint8_t flags = 0;

                if (!CWorldScene::FrustumCull(&chunk->m_bbox)) {
                    C3Vector nearest(0.0f, 0.0f, 0.0f);
                    CWorldScene::GetNearestCornerToCamera(&chunk->m_bbox, &nearest);
                    chunk->m_distToCamera = CWorldScene::camPlane.n.z * nearest.z + CWorldScene::camPlane.n.y * nearest.y + CWorldScene::camPlane.n.x * nearest.x + CWorldScene::camPlane.d;

                    int32_t index = CMapChunk::cornerVertexIndex[CMapChunk::farCornerIndex];
                    C3Vector corner;
                    corner.x = CMapChunk::vertexList[index].x + chunk->m_topLeftCoords.x;
                    corner.y = CMapChunk::vertexList[index].y + chunk->m_topLeftCoords.y;
                    corner.z = chunk->m_height[index] + chunk->m_topLeftCoords.z;
                    s_corners[block.first + i] = corner;
                    s_bucket[block.first + i] = BucketOf(corner);
                    flags |= kChunkVisible;
                }

                if (!(chunk->m_liquidBounds.t.x < chunk->m_liquidBounds.b.x) && !CWorldScene::FrustumCull(&chunk->m_liquidBounds)) {
                    flags |= kWaterMaybe;
                }

                s_flags[block.first + i] = flags;
            }
        }
    }

    void Begin() {
        s_chunks.clear();
        s_blocks.clear();
        s_deferring = Enabled();
    }

    void Finish() {
        if (!s_deferring) {
            return;
        }
        s_deferring = false;

        const uint32_t chunkCount = static_cast<uint32_t>(s_chunks.size());
        const uint32_t blockCount = static_cast<uint32_t>(s_blocks.size());
        if (!blockCount) {
            return;
        }

        if (s_flags.size() < chunkCount) {
            s_flags.resize(chunkCount);
            s_corners.resize(chunkCount);
            s_bucket.resize(chunkCount);
        }
        s_mxcsr = _mm_getcsr();
        s_chunkCount = chunkCount;

        {
        WXL_FRAME_SCOPE("Areas.GroundTests");
        M2WorkPool::Pool* pool = M2WorkPool::Get();
        if (pool && chunkCount >= 128) {
            pool->Run(blockCount, &TestBlock, nullptr);
            wxl::frame::Count("helper pool: ground-prep jobs the main thread did itself %", 100.0 * pool->CallerJobs() / blockCount);
        } else {
            for (uint32_t b = 0; b < blockCount; b++) {
                TestBlock(b, nullptr);
            }
        }
        }

        WXL_FRAME_SCOPE("Areas.GroundToScene");
        // The ground pieces go into their slices on the helper threads, one job a slice (each slice
        // keeps the original order); the water stays here (other lists, rarely more than a few).
        M2WorkPool::Pool* pool = M2WorkPool::Get();
        const bool linkJobs = pool && chunkCount >= 128;
        if (linkJobs) {
            pool->Run(64, &LinkSlice, nullptr);
        }
        for (uint32_t k = 0; k < chunkCount; k++) {
            if (!linkJobs && (s_flags[k] & kChunkVisible)) {
                CWorldScene::AddMapChunkToRenderList(s_chunks[k], &s_corners[k]);
            }
            if (s_flags[k] & kWaterMaybe) {
                s_chunks[k]->CullAndBucketChunk(); // repeats the water test, then buckets the water in view
            }
        }
    }
}

#endif

// VERIFY: b5606f47 manual
// OFFSET: 0x007D6BF0
void CMapArea::Update(int32_t addToScene, CiRect* chunkRect) {
#if defined(WOWDECOMP_ARCH_64)
    // Not in the original: at long view distances thousands of ground pieces sit near the view
    // each frame but only a few dozen can be seen, and each was tested against the view on its own.
    // Here the block's pieces are made ready first (as before), then the box around the whole
    // block is tested once: if the block is out of view, so is every piece in it (the view test
    // only says "out" when a box is wholly behind one side of the view), and the pieces are
    // skipped. Otherwise each piece is offered to the scene exactly as before, in the same order.
    const bool inView = addToScene && CWorldScene::InsideFrustumRect(chunkRect);
    WXL_FRAME_SCOPE(inView ? "Areas.GroundInView" : "Areas.GroundOutOfView");
    CMapChunk* ready[16 * 16];
    uint32_t readyCount = 0;
    CAaBox blockBox;
    bool haveBox = false;
#endif
    for (int32_t chunkY = chunkRect->minY; chunkY <= chunkRect->maxY; chunkY++) {
        int32_t localY = chunkY & MAP_CHUNK_INDEX_MASK;

        for (int32_t chunkX = chunkRect->minX; chunkX <= chunkRect->maxX; chunkX++) {
            int32_t localX = chunkX & MAP_CHUNK_INDEX_MASK;

            if (chunkX >= CWorld::gbChunkRect.minX && chunkX <= CWorld::gbChunkRect.maxX && chunkY >= CWorld::gbChunkRect.minY && chunkY <= CWorld::gbChunkRect.maxY) {
                CMapChunk** slot = &this->m_mapChunks[localX + MAP_CHUNKS_PER_AREA_AXIS * localY];
                CMapChunk* chunk = *slot;

                if (!chunk) {
                    this->PrepareChunk(localX, localY);
                    chunk = *slot;
                }

#if defined(WOWDECOMP_ARCH_64)
                if (inView && readyCount < 16 * 16) {
                    ready[readyCount++] = chunk;
                    if (MapGroundJobs::s_deferring) {
                        continue; // the helper threads work out the block's box
                    }
                    const CAaBox* boxes[2] = { &chunk->m_bbox, &chunk->m_liquidBounds };
                    for (const CAaBox* box : boxes) {
                        if (box == &chunk->m_liquidBounds && box->t.x < box->b.x) {
                            continue; // no water in this piece
                        }
                        if (!haveBox) {
                            blockBox = *box;
                            haveBox = true;
                        } else {
                            blockBox.b.Minimize(box->b);
                            blockBox.t.Maximize(box->t);
                        }
                    }
                }
#else
                if (addToScene && CWorldScene::InsideFrustumRect(chunkRect)) {
                    CWorldScene::AddMapChunk(chunk);
                    chunk->CullAndBucketChunk();
                }
#endif
            } else {
                CMapChunk* chunk = this->m_mapChunks[MAP_CHUNKS_PER_AREA_AXIS * localY + localX];

                if (chunk) {
                    this->m_mapChunks[MAP_CHUNKS_PER_AREA_AXIS * chunk->m_aIndex.y + chunk->m_aIndex.x] = nullptr;
                    CMap::FreeBaseObjLink(chunk->m_parentLinkList.Head());
                    CMapArea::PurgeChunk(chunk);
                }
            }
        }
    }

#if defined(WOWDECOMP_ARCH_64)
    if (readyCount == 0) {
        return;
    }

#if WXL_FRAME_ENABLED
    wxl::frame::Count("ground pieces near the view", static_cast<double>(readyCount));
#endif

    if (MapGroundJobs::s_deferring) {
        // Tested on the helper threads at the end of CMap::PreUpdateAreas, then offered to the
        // scene there, in this same order.
        MapGroundJobs::Block block;
        block.first = static_cast<uint32_t>(MapGroundJobs::s_chunks.size());
        block.count = readyCount;
        MapGroundJobs::s_chunks.insert(MapGroundJobs::s_chunks.end(), ready, ready + readyCount);
        MapGroundJobs::s_blocks.push_back(block);
        return;
    }

    if (haveBox && CWorldScene::FrustumCull(&blockBox)) {
        return; // the whole block is out of view
    }

#if WXL_FRAME_ENABLED
    wxl::frame::Count("ground pieces checked against the view", static_cast<double>(readyCount));
#endif

    for (uint32_t i = 0; i < readyCount; i++) {
        CWorldScene::AddMapChunk(ready[i]);
        ready[i]->CullAndBucketChunk();
    }
#endif
}

// VERIFY: 1e0fb652 manual
// OFFSET: 0x007D6D20
void CMapArea::LoadTextures(char* fileNames, uint32_t fileNamesSize) {
    uint32_t offset = 0;
    int32_t streaming = SFile::IsStreamingMode();

    this->m_textures.m_chunk = 16;

    if (!fileNamesSize) {
        return;
    }

    do {
        CMapAreaTexture* areaTexture = this->m_textures.New();
        areaTexture->m_textureName = &fileNames[offset];
        areaTexture->m_texture = nullptr;

        if (!streaming) {
            this->LoadTerrainTexture(&this->m_textures.m_data[this->m_textures.Count() - 1], this->m_textures.Count() - 1);
        }

        while (fileNames[offset]) {
            offset++;
        }

        offset++;
    } while (offset < fileNamesSize);
}

// VERIFY: 2e3ea90a manual
// OFFSET: 0x007D6EF0
void CMapArea::ProcessIffChunks() {
    wxl::seam::MapArea::ProcessIffChunks::Before(this);
    SIffChunk* version = static_cast<SIffChunk*>(this->m_fileBuffer);
    uint8_t* header = reinterpret_cast<uint8_t*>(&version->m_data) + version->m_size + offsetof(SIffChunk, m_data);

    this->m_header = reinterpret_cast<SMAreaHeader*>(header);
    this->m_chunkInfo = reinterpret_cast<SMChunkInfo*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mcin)->m_data);
    char* textureNames = reinterpret_cast<char*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mtex)->m_data);
    this->m_doodadDef = reinterpret_cast<SMDoodadDef*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mddf)->m_data);
    this->m_mapObjDef = reinterpret_cast<SMMapObjDef*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_modf)->m_data);
    this->m_m2FileNames = reinterpret_cast<char*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mmdx)->m_data);
    this->m_wmoFileNames = reinterpret_cast<char*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mwmo)->m_data);
    this->m_modelFilenamesOffsets = reinterpret_cast<uint32_t*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mmid)->m_data);
    this->m_wmoFilenamesOffsets = reinterpret_cast<uint32_t*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mwid)->m_data);

    if (this->m_header->m_flags & SMAreaHeader::FLAGS::HAS_FLYING_BBOX) {
        this->m_flyingBbox = reinterpret_cast<int16_t*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mfbo)->m_data);
    }

    if (this->m_header->m_mh2o && reinterpret_cast<SIffChunk*>(header + this->m_header->m_mh2o)->m_size) {
        void* mem = SMemAlloc(sizeof(Liquid::CAreaData), __FILE__, __LINE__, 0);
        Liquid::CAreaData* liquid = mem ? new (mem) Liquid::CAreaData(nullptr) : nullptr;
        this->m_liquid = liquid;
        liquid->SetData(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mh2o)->m_data);
    }

    if (this->m_header->m_mtxf) {
        this->m_textureFlags = reinterpret_cast<int32_t*>(&reinterpret_cast<SIffChunk*>(header + this->m_header->m_mtxf)->m_data);
    }

    this->LoadTextures(textureNames, reinterpret_cast<SIffChunk*>(header + this->m_header->m_mtex)->m_size);

    this->m_doodadDefCount = reinterpret_cast<SIffChunk*>(header + this->m_header->m_mddf)->m_size / sizeof(SMDoodadDef);
    this->m_mapObjDefCount = reinterpret_cast<SIffChunk*>(header + this->m_header->m_modf)->m_size / sizeof(SMMapObjDef);
    wxl::seam::MapArea::ProcessIffChunks::After(this);
}

// VERIFY: ff270d7a auto
// OFFSET: 0x007D7020
void CMapArea::AsyncCallback(void* param) {
    if (wxl::seam::Listening(WXL_EV_TerrainTileLoad)) {
        wxl::seam::MapArea::AsyncCallback::Before(param);
    }

    CMapArea* area = static_cast<CMapArea*>(param);

    area->ProcessIffChunks();
    AsyncFileReadDestroyObject(area->m_asyncObject);
    area->m_asyncObject = nullptr;
    area->m_file = nullptr;
}

// VERIFY: e0ce6011 manual
// OFFSET: 0x007D7050
CMapArea::CMapArea() {
    this->m_index.x = 0;
    this->m_index.y = 0;
    this->m_tileChunkIndex.x = 0;
    this->m_tileChunkIndex.y = 0;
    this->m_chunkLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, m_refLink));
    this->m_file = nullptr;
    this->m_asyncObject = nullptr;
    memset(this->m_mapChunks, 0, sizeof(this->m_mapChunks));
    this->m_fileBuffer = nullptr;
    this->m_fileSize = 0;
    this->unused_008C = 0;
    this->m_doodadDef = nullptr;
    this->m_mapObjDef = nullptr;
    this->m_chunkInfo = nullptr;
    this->m_doodadDefCount = 0;
    this->m_mapObjDefCount = 0;
    this->m_m2FileNames = nullptr;
    this->m_wmoFileNames = nullptr;
    this->m_modelFilenamesOffsets = nullptr;
    this->m_wmoFilenamesOffsets = nullptr;
    this->m_flyingBbox = nullptr;
    this->m_textureFlags = nullptr;
    this->m_liquid = nullptr;
}

// VERIFY: 09d8cf56 auto
// OFFSET: 0x007D7150
void CMapArea::Load(const char* fileName) {
    CMap::SafeOpen(fileName, &this->m_file);
    this->m_fileSize = SFileGetFileSize(this->m_file, nullptr);
    this->m_fileBuffer = CMapArea::AllocAsyncLoadBuffer(this->m_fileSize);
    this->m_asyncObject = AsyncFileReadAllocObject();
    this->m_asyncObject->m_file = this->m_file;
    this->m_asyncObject->m_buffer = this->m_fileBuffer;
    this->m_asyncObject->m_size = this->m_fileSize;
    this->m_asyncObject->m_userArg = this;
    this->m_asyncObject->m_userPostloadCallback = &CMapArea::AsyncCallback;
    AsyncFileReadObject(this->m_asyncObject, 0);
}

namespace {

struct LiquidChunkAndDistance {
    /* 0000 */ CMapChunk* m_chunk;
    /* 0004 */ CChunkLiquid* m_liquid;
    /* 0008 */ float m_distance;
};

}

// VERIFY: 38a1ef74 manual
// OFFSET: 0x0079BAD0
static void SortLiquidChunks(LiquidChunkAndDistance* array, uint32_t count) {
    if (count < 2) {
        return;
    }

    uint32_t start = (count >> 1) + 1;
    LiquidChunkAndDistance* last = &array[count - 1];

    for (;;) {
        if (start > 1) {
            start--;
        } else {
            LiquidChunkAndDistance swap = array[0];
            array[0] = *last;
            *last = swap;
            count--;

            if (count == 1) {
                return;
            }

            last--;
        }

        uint32_t index = start;
        LiquidChunkAndDistance* node = &array[start - 1];

        while (2 * index <= count) {
            index *= 2;
            LiquidChunkAndDistance* parent = node;
            node = &array[index - 1];

            if (index < count && node[0].m_distance - node[1].m_distance < 0.0f) {
                index++;
                node++;
            }

            if (parent->m_distance - node->m_distance >= 0.0f) {
                break;
            }

            LiquidChunkAndDistance swap = *parent;
            *parent = *node;
            *node = swap;
        }
    }
}

// VERIFY: 11cb6f50 manual
// OFFSET: 0x0079C360
void CMapArea::QueryLiquidSounds(C3Vector* pos, float radius, TSGrowableArray<World::LiquidQueryResult>& results) {
    float relY = -(pos->y - this->m_topLeft2.y);
    int32_t chunkX = CMath::fint_(-(pos->x - this->m_topLeft2.x) * OO_COORD_TO_CHUNK - 0.5f);
    int32_t chunkY = CMath::fint_(relY * OO_COORD_TO_CHUNK - 0.5f);
    int32_t chunkRadius = CMath::fint_(static_cast<float>(ceil(radius * OO_COORD_TO_CHUNK_RADIUS)) - 0.5f);
    int32_t rowStart = chunkX - chunkRadius <= 0 ? 0 : chunkX - chunkRadius;
    int32_t colStart = chunkY - chunkRadius <= 0 ? 0 : chunkY - chunkRadius;
    int32_t rowEnd = chunkX + chunkRadius >= MAP_CHUNKS_PER_AREA_AXIS - 1 ? MAP_CHUNKS_PER_AREA_AXIS - 1 : chunkX + chunkRadius;
    int32_t colEnd = chunkY + chunkRadius >= MAP_CHUNKS_PER_AREA_AXIS - 1 ? MAP_CHUNKS_PER_AREA_AXIS - 1 : chunkY + chunkRadius;
    float radiusSq = radius * radius;

    TSGrowableArray<LiquidChunkAndDistance> chunks;

    for (int32_t row = rowStart; row <= rowEnd; row++) {
        for (int32_t col = colStart; col <= colEnd; col++) {
            CMapChunk* chunk = this->m_mapChunks[row * MAP_CHUNKS_PER_AREA_AXIS + col];

            if (!chunk) {
                continue;
            }

            for (CChunkLiquid* liquid = chunk->m_liquidChunkLinkList.Head(); liquid; liquid = chunk->m_liquidChunkLinkList.Next(liquid)) {
                float height = (liquid->m_height.m_h + liquid->m_height.m_l) * 0.5f;
                LiquidChunkAndDistance* entry = chunks.New();
                entry->m_chunk = chunk;
                entry->m_liquid = liquid;
                float dx = chunk->m_topLeftCoords.x - HALF_LIQUID_TILE_GRID_SIZE - pos->x;
                float dy = chunk->m_topLeftCoords.y - HALF_LIQUID_TILE_GRID_SIZE - pos->y;
                float dz = height - pos->z;
                entry->m_distance = dx * dx + dz * dz + dy * dy - HALF_LIQUID_TILE_GRID_SIZE_SQ;
            }
        }
    }

    if (!chunks.Count()) {
        return;
    }

    SortLiquidChunks(chunks.m_data, chunks.Count());

    for (LiquidChunkAndDistance* entry = chunks.m_data; entry != chunks.m_data + chunks.Count(); entry++) {
        CChunkLiquid* liquid = entry->m_liquid;

        if (liquid->m_tiles) {
            CMapChunk* chunk = entry->m_chunk;
            float dx = chunk->m_topLeftCoords.x - pos->x;
            float dy = chunk->m_topLeftCoords.y - pos->y;
            float dz = (liquid->m_height.m_h + liquid->m_height.m_l) * 0.5f - pos->z;

            for (uint32_t row = 0; row < LIQUID_TILES_PER_CHUNK_AXIS; row++) {
                for (uint32_t col = 0; col < LIQUID_TILES_PER_CHUNK_AXIS; col++) {
                    if ((reinterpret_cast<const uint8_t*>(liquid->m_tiles)[row * LIQUID_TILES_PER_CHUNK_AXIS + col] & 0xF) != 0xF) {
                        if (dx * dx + dy * dy + dz * dz > radiusSq) {
                            continue;
                        }

                        World::LiquidQueryResult* result = results.New();
                        result->m_liquidType = liquid->m_type;
                        result->m_offset.x = dx;
                        result->m_offset.y = dy;
                        result->m_offset.z = dz;
                    }

                    dy -= SMOLTILE_SIZE;
                }

                dy += LIQUID_TILE_GRID_SIZE;
                dx -= SMOLTILE_SIZE;
            }
        } else {
            CMapChunk* chunk = entry->m_chunk;
            float relTileY = -(pos->y - chunk->m_topLeftCoords.y);
            float relTileX = -(pos->x - chunk->m_topLeftCoords.x);
            int32_t tileRadius = CMath::fint_(static_cast<float>(ceil(radius * OOSMOLTILE_SIZE)) - 0.5f);
            int32_t tileY = CMath::fint_(relTileY * OO_COORD_TO_SUBCHUNK - 0.5f);
            int32_t tileX = CMath::fint_(relTileX * OO_COORD_TO_SUBCHUNK - 0.5f);
            int32_t tileRowStart = tileX - tileRadius;
            int32_t tileColStart = tileY - tileRadius;
            int32_t tileRowEnd = tileX + tileRadius + 1;
            int32_t tileColEnd = tileY + tileRadius + 1;

            if (tileColEnd >= liquid->m_tileEnd.y) {
                tileColEnd = liquid->m_tileEnd.y;
            }

            if (tileRowEnd >= liquid->m_tileEnd.x) {
                tileRowEnd = liquid->m_tileEnd.x;
            }

            if (tileColStart <= liquid->m_tileBegin.y) {
                tileColStart = liquid->m_tileBegin.y;
            }

            if (tileRowStart <= liquid->m_tileBegin.x) {
                tileRowStart = liquid->m_tileBegin.x;
            }

            if (tileRowStart >= tileRowEnd || tileColStart >= tileColEnd) {
                continue;
            }

            float dx = chunk->m_topLeftCoords.x - static_cast<float>(tileRowStart) * SMOLTILE_SIZE - HALF_SMOLTILE_SIZE - pos->x;
            float dy = chunk->m_topLeftCoords.y - static_cast<float>(tileColStart) * SMOLTILE_SIZE - HALF_SMOLTILE_SIZE - pos->y;
            float dz = (liquid->m_height.m_h + liquid->m_height.m_l) * 0.5f - pos->z;

            int32_t colBegin = tileColStart - liquid->m_tileBegin.y;
            int32_t colEnd = tileColEnd - liquid->m_tileBegin.y;
            int32_t colSpan = colEnd - colBegin;
            int32_t rowLast = tileRowEnd - liquid->m_tileBegin.x;
            int32_t stride = liquid->m_tileEnd.y - liquid->m_tileBegin.y;
            int32_t rowFirst = tileRowStart - liquid->m_tileBegin.x;

            if (rowFirst >= rowLast) {
                continue;
            }

            float rowStep = static_cast<float>(colSpan) * SMOLTILE_SIZE;
            int32_t bitIndex = rowFirst * stride;

            for (int32_t rows = rowLast - rowFirst; rows; rows--) {
                for (int32_t col = colBegin; col < colEnd; col++) {
                    if (liquid->m_tileBits.Get(bitIndex + col) && dy * dy + dx * dx + dz * dz <= radiusSq) {
                        World::LiquidQueryResult* result = results.New();
                        result->m_liquidType = liquid->m_type;
                        result->m_offset.x = dx;
                        result->m_offset.y = dy;
                        result->m_offset.z = dz;
                    }

                    dy -= SMOLTILE_SIZE;
                }

                bitIndex += stride;
                dy += rowStep;
                dx -= SMOLTILE_SIZE;
            }
        }
    }
}

// VERIFY: e54d69d6 manual
// OFFSET: [0x007D6E10, 0x007D7120]
CMapArea::~CMapArea() {
    if (this->m_liquid) {
        SMemFree(this->m_liquid, __FILE__, __LINE__, 0);
        this->m_liquid = nullptr;
    }

    if (this->m_fileBuffer) {
        CMapArea::FreeAsyncLoadBuffer(this->m_fileBuffer, this->m_fileSize);
    }

    this->unused_008C = 0;
    this->m_doodadDef = nullptr;
    this->m_mapObjDef = nullptr;
    this->m_chunkInfo = nullptr;
    this->m_doodadDefCount = 0;
    this->m_mapObjDefCount = 0;
    this->m_m2FileNames = nullptr;
    this->m_wmoFileNames = nullptr;
    this->m_modelFilenamesOffsets = nullptr;
    this->m_wmoFilenamesOffsets = nullptr;
}
