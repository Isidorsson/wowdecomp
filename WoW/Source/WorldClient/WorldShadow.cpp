#include "WoW/Source/WorldClient/WorldShadow.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/Types.h"
#include "Engine/Source/Gx/CGxBuf.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Gxu/Gxu.h"
#include "Engine/Source/Model2/M2Light.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"
#include "Engine/Source/ShaderEffect/ShaderEffectManager.h"
#include "Engine/Source/ShaderEffect/ShadowCache.h"
#include "Engine/Source/Tempest/CAaBox.h"
#include "Engine/Source/Tempest/CFrustum.h"
#include "Engine/Source/Tempest/Color.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/Object/ObjectClient/Object_C.h"
#include "WoW/Source/UIUtil/Camera.h"
#include "WoW/Source/Ui/WorldFrame.h"
#include "WoW/Source/WorldClient/CMapBaseObjLink.h"
#include "WoW/Source/WorldClient/DayNight__DNInfo.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/MapArea.h"
#include "WoW/Source/WorldClient/MapChunk.h"
#include "WoW/Source/WorldClient/MapDoodadDef.h"
#include "WoW/Source/WorldClient/MapEntity.h"
#include "WoW/Source/WorldClient/MapLight.h"
#include "WoW/Source/WorldClient/MapObj.h"
#include "WoW/Source/WorldClient/MapObjDef.h"
#include "WoW/Source/WorldClient/MapObjGroup.h"
#include "WoW/Source/WorldClient/MapRenderChunk.h"
#include "WoW/Source/WorldClient/ShadowQuery.h"
#include "WoW/Source/WorldClient/World.h"
#include "WoW/Source/WorldClient/WorldConstants.h"
#include "WoW/Source/WorldClient/WorldSun.h"

static CVar* s_cvShadow;
static CVar* s_cvStrength;
static CVar* s_cvDebug;

static CVar* RegisterShadow(const char* name, const char* help, CVAR_FLAGS flags, const char* value) {
    return CVar::Register(name, help, flags, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

void WorldShadowRegisterCVars() {
    s_cvShadow = RegisterShadow("worldShadow", "The sun's shadows over the whole world (Vulkan only): 0 off, 1 low, 2 medium, 3 high", CVAR_FLAGS::CVAR_ARCHIVE, "0");
    s_cvStrength = RegisterShadow("worldShadowStrength", "The sun's shadows: how much of its light they take (0 - 1)", CVAR_FLAGS::CVAR_ARCHIVE, "0.6");
    s_cvDebug = RegisterShadow("worldShadowDebug", "The sun's shadows: 1 shows how well the maps agree with the world, 2 the rings", CVAR_FLAGS::CVAR_NONE, "0");
}

#if defined(WOWDECOMP_ARCH_64)

#include "Engine/Source/Gx/CGxDeviceVk/CGxDeviceVk.h"
#include "WarcraftXL/GxVulkan.h"

static const uint32_t MAX_RINGS = 4;

struct ShadowLevel {
    int32_t m_size;
    float m_radius[MAX_RINGS];
};

static const ShadowLevel s_levels[3] = {
    { 1024, { 16.0f, 50.0f, 160.0f, 550.0f } },
    { 2048, { 18.0f, 60.0f, 200.0f, 700.0f } },
    { 4096, { 20.0f, 70.0f, 240.0f, 900.0f } },
};

// Frames after which a ring is drawn again though the viewer and the light stood still: what moves in it, and what has
// been loaded since. The two near ones are drawn each frame.
static const uint32_t s_refresh[MAX_RINGS] = { 1, 1, 8, 30 };

// The light's camera stands this far before a ring's middle and sees twice as far.
static const float LIGHT_BACK = 2000.0f;
// A map's value for each yard from the light's camera: as the original's shadow maps, 1 is the end of its sight.
static const float DEPTH_SCALE = 0.00025f;
// sin(8 degrees): a lower light would draw shadows without end.
static const double LOWEST = 0.13917;

struct Axis {
    double x;
    double y;
    double z;

    double Along(const C3Vector& p) const {
        return this->x * p.x + this->y * p.y + this->z * p.z;
    }
};

struct ShadowRing {
    CGxTex* m_tex;
    int32_t m_size;
    float m_radius;
    bool m_drawn;
    uint32_t m_frame; // When it was drawn last.
    // The light's axes: right and up over the map, and away from the light.
    Axis m_right;
    Axis m_up;
    Axis m_away;
    // The middle on them. Right and up in whole texels, or the edges would crawl as the viewer moves.
    double m_atRight;
    double m_atUp;
    double m_atAway;
};

static ShadowRing s_rings[MAX_RINGS];
static ShadowQueryBuffers s_casters;
static uint32_t s_stamp;
static uint32_t s_frame;
static bool s_on;
static bool s_shown;

// --- The terrain as a caster ------------------------------------------------------------------------------------------

// A tile's terrain with every vertex, whether it is in sight or not. Chunks one after the other in both buffers.
struct ShadowTile {
    CMapArea* m_area;
    int32_t m_mapId;
    CGxPool* m_vertexPool;
    CGxPool* m_indexPool;
    CGxBuf* m_vertices;
    CGxBuf* m_indices;
    C3Vector m_origin;
    uint32_t m_starts[MAP_CHUNKS_PER_AREA + 1];
};

static ShadowTile* s_tiles[MAP_AREA_COUNT];

static void DropTile(int32_t index) {
    ShadowTile* tile = s_tiles[index];

    if (!tile) {
        return;
    }

    g_theGxDevicePtr->BufDestroy(tile->m_vertices);
    g_theGxDevicePtr->BufDestroy(tile->m_indices);
    g_theGxDevicePtr->PoolDestroy(tile->m_vertexPool);
    g_theGxDevicePtr->PoolDestroy(tile->m_indexPool);
    delete tile;
    s_tiles[index] = nullptr;
}

static bool IsLoaded(const CMapArea* area) {
    return area && !area->m_asyncObject;
}

static void FillTile(ShadowTile* tile) {
    CMapArea* area = tile->m_area;
    C3Vector* vertices = reinterpret_cast<C3Vector*>(g_theGxDevicePtr->BufLock(tile->m_vertices));

    for (int32_t i = 0; i < MAP_CHUNKS_PER_AREA; i++) {
        const CMapChunk* chunk = area->m_mapChunks[i];

        for (int32_t v = 0; v < TERRAIN_CHUNK_VERTEX_COUNT; v++, vertices++) {
            if (!chunk) {
                *vertices = C3Vector(0.0f, 0.0f, 0.0f);
                continue;
            }

            vertices->x = CMapChunk::vertexList[v].x + (chunk->m_topLeftCoords.x - tile->m_origin.x);
            vertices->y = CMapChunk::vertexList[v].y + (chunk->m_topLeftCoords.y - tile->m_origin.y);
            vertices->z = chunk->m_height[v] + chunk->m_topLeftCoords.z;
        }
    }

    g_theGxDevicePtr->BufUnlock(tile->m_vertices, 0);
    tile->m_vertices->m_hasData = 1;

    uint16_t* indices = reinterpret_cast<uint16_t*>(g_theGxDevicePtr->BufLock(tile->m_indices));
    uint32_t count = 0;

    for (int32_t i = 0; i < MAP_CHUNKS_PER_AREA; i++) {
        tile->m_starts[i] = count;

        if (area->m_mapChunks[i]) {
            count += area->m_mapChunks[i]->CreateIndices(reinterpret_cast<char*>(indices + count), i * TERRAIN_CHUNK_VERTEX_COUNT);
        }
    }

    tile->m_starts[MAP_CHUNKS_PER_AREA] = count;
    g_theGxDevicePtr->BufUnlock(tile->m_indices, 0);
    tile->m_indices->m_hasData = 1;
}

// Makes the tiles that have been loaded since and drops those that are gone, at most one new one a frame. True when one
// was made.
static bool UpdateTiles() {
    bool made = false;

    for (int32_t i = 0; i < MAP_AREA_COUNT; i++) {
        CMapArea* area = CMap::m_areaTable[i];
        ShadowTile* tile = s_tiles[i];

        if (tile && (tile->m_area != area || tile->m_mapId != s_mapId || !IsLoaded(area))) {
            DropTile(i);
            tile = nullptr;
        }

        if (tile || made || !IsLoaded(area) || !area->m_mapChunks[0]) {
            continue;
        }

        const uint32_t vertexCount = MAP_CHUNKS_PER_AREA * TERRAIN_CHUNK_VERTEX_COUNT;
        const uint32_t indexCount = MAP_CHUNKS_PER_AREA * TERRAIN_INDEX_COUNT_PER_CHUNK;
        tile = new ShadowTile();
        tile->m_area = area;
        tile->m_mapId = s_mapId;
        tile->m_origin = area->m_mapChunks[0]->m_topLeftCoords;
        tile->m_origin.z = 0.0f;
        tile->m_vertexPool = g_theGxDevicePtr->PoolCreate(GxPoolTarget_Vertex, GxPoolUsage_Static, vertexCount * sizeof(C3Vector), GxPoolHintBit_Unk0, "WorldShadow_vtx");
        tile->m_indexPool = g_theGxDevicePtr->PoolCreate(GxPoolTarget_Index, GxPoolUsage_Static, indexCount * sizeof(uint16_t), GxPoolHintBit_Unk0, "WorldShadow_idx");
        tile->m_vertices = g_theGxDevicePtr->BufCreate(tile->m_vertexPool, sizeof(C3Vector), vertexCount, 0);
        tile->m_indices = g_theGxDevicePtr->BufCreate(tile->m_indexPool, sizeof(uint16_t), indexCount, 0);
        FillTile(tile);
        s_tiles[i] = tile;
        made = true;
    }

    return made;
}

// --- What casts into a ring -------------------------------------------------------------------------------------------

static bool Reaches(const ShadowRing& ring, const CAaBox& box) {
    const C3Vector middle = (box.b + box.t) * 0.5f;
    const C3Vector half = (box.t - box.b) * 0.5f;
    const Axis* axes[2] = { &ring.m_right, &ring.m_up };
    const double at[2] = { ring.m_atRight, ring.m_atUp };

    for (int32_t i = 0; i < 2; i++) {
        const double reach = std::fabs(axes[i]->x) * half.x + std::fabs(axes[i]->y) * half.y + std::fabs(axes[i]->z) * half.z;

        if (std::fabs(axes[i]->Along(middle) - at[i]) > ring.m_radius + reach) {
            return false;
        }
    }

    return true;
}

static void GatherModel(CM2Model* model) {
    // Out of sight only a model's first bone is made for the shadow (CM2Model::AnimateSM): with more of them they all are.
    if ((model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) && model->m_shared->m_data->m_bones.m_count > 1) {
        model->Animate();
    }

    model->GatherModelBatchesShadowMap(s_casters.m_untextured, s_casters.m_textured);
}

static void GatherDoodad(const ShadowRing& ring, CMapDoodadDef* doodad, float smallest) {
    // One doodad hangs in several chunks or groups.
    const uint8_t stamp[3] = { static_cast<uint8_t>(s_stamp), static_cast<uint8_t>(s_stamp >> 8), static_cast<uint8_t>(s_stamp >> 16) };

    if (!memcmp(doodad->m_shadowStamps, stamp, sizeof(stamp))) {
        return;
    }

    memcpy(doodad->m_shadowStamps, stamp, sizeof(stamp));

    if (!doodad->m_model || !(doodad->m_flags & MAPOBJ_FLAG_PREPARED) || doodad->m_sphere.r < smallest || !Reaches(ring, doodad->m_bbox) || CWorldScene::IsBeyondFadeDistance(doodad->m_sphere.c, doodad->m_fadeLevel)) {
        return;
    }

    GatherModel(doodad->m_model);
}

static void Gather(const ShadowRing& ring) {
    const float smallest = std::max(0.2f, 3.0f * ring.m_radius / ring.m_size);
    s_casters.m_groupCount = 0;
    s_casters.m_untextured.m_count = 0;
    s_casters.m_textured.m_count = 0;
    s_stamp = (s_stamp + 1) & 0xFFFFFF;
    s_stamp += !s_stamp;

    for (CMapEntity* entity = CMap::entityList.Head(); entity; entity = CMap::entityList.Next(entity)) {
        if (!entity->m_model || (entity->m_staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_HIDDEN)) {
            continue;
        }

        if ((entity->m_flags & MAPOBJ_FLAG_INTERIOR) && !(entity->m_staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_BLEND_OUTDOOR_LIGHT)) {
            continue;
        }

        if (entity->m_sphere.r >= smallest && Reaches(ring, entity->m_bbox)) {
            GatherModel(entity->m_model);
        }
    }

    for (CMapObjDef* def = CMap::mapObjDefHash.m_fulllist.Head(); def; def = CMap::mapObjDefHash.Next(def)) {
        if ((def->m_flags & MAPOBJ_FLAG_DISABLED) || !Reaches(ring, def->m_bbox)) {
            continue;
        }

        const uint32_t groupCount = def->m_defGroups.m_count == 0xFFFFFFFF ? def->m_defGroups.m_dynamic.m_count : def->m_defGroups.m_count;

        for (uint32_t i = 0; i < groupCount; i++) {
            CMapObjDefGroup* defGroup = def->m_defGroups[i];
            CMapObjGroup* group = def->m_owner->GetGroup(i, 0);

            if (!group || !(group->m_flags & CMapObjGroup::MOGP_FLAGS::F_EXTERIOR_CLASSIFICATION_MASK) || !Reaches(ring, defGroup->m_bbox)) {
                continue;
            }

            if (s_casters.m_groupCount < 0x800) {
                s_casters.m_groupMatrices[s_casters.m_groupCount] = &def->m_mat;
                s_casters.m_groups[s_casters.m_groupCount++] = group;
            }

            for (CMapBaseObjLink* link = defGroup->m_doodadDefLinkList.Head(); link; link = defGroup->m_doodadDefLinkList.Next(link)) {
                GatherDoodad(ring, static_cast<CMapDoodadDef*>(link->m_owner), smallest);
            }
        }
    }

    for (int32_t i = 0; i < MAP_AREA_COUNT; i++) {
        CMapArea* area = CMap::m_areaTable[i];

        if (!IsLoaded(area)) {
            continue;
        }

        for (CMapChunk* chunk : area->m_mapChunks) {
            if (!chunk) {
                continue;
            }

            // What stands on a chunk may reach far above it.
            CAaBox column = chunk->m_bbox;
            column.b.z -= 100.0f;
            column.t.z += 300.0f;

            if (!Reaches(ring, column)) {
                continue;
            }

            for (CMapBaseObjLink* link = chunk->m_doodadDefLinkList.Head(); link; link = chunk->m_doodadDefLinkList.Next(link)) {
                GatherDoodad(ring, static_cast<CMapDoodadDef*>(link->m_owner), smallest);
            }
        }
    }
}

// --- Drawing a ring ---------------------------------------------------------------------------------------------------

// The light's view for places from @p from, as GxuXformCreateLookAtXXX makes it.
static C44Matrix ViewFrom(const ShadowRing& ring, const C3Vector& from) {
    C44Matrix view;
    view.a0 = static_cast<float>(ring.m_right.x);
    view.b0 = static_cast<float>(ring.m_right.y);
    view.c0 = static_cast<float>(ring.m_right.z);
    view.d0 = static_cast<float>(ring.m_right.Along(from) - ring.m_atRight);
    view.a1 = static_cast<float>(ring.m_up.x);
    view.b1 = static_cast<float>(ring.m_up.y);
    view.c1 = static_cast<float>(ring.m_up.z);
    view.d1 = static_cast<float>(ring.m_up.Along(from) - ring.m_atUp);
    view.a2 = static_cast<float>(ring.m_away.x);
    view.b2 = static_cast<float>(ring.m_away.y);
    view.c2 = static_cast<float>(ring.m_away.z);
    view.d2 = static_cast<float>(ring.m_away.Along(from) - ring.m_atAway + LIGHT_BACK);
    return view;
}

static void DrawTerrain(const ShadowRing& ring, const C3Vector& camera) {
    CShaderEffect::SetAlphaRef(0.0f);
    CShaderEffect::SetDefaultShaders(0);
    GxRsSet(GxRs_Texture0, 0);

    for (int32_t i = 0; i < MAP_AREA_COUNT; i++) {
        ShadowTile* tile = s_tiles[i];

        if (!tile || !IsLoaded(tile->m_area)) {
            continue;
        }

        bool bound = false;
        CGxBatch batch;
        batch.m_primType = GxPrim_Triangles;
        batch.m_count = 0;

        for (int32_t c = 0; c <= MAP_CHUNKS_PER_AREA; c++) {
            const CMapChunk* chunk = c < MAP_CHUNKS_PER_AREA ? tile->m_area->m_mapChunks[c] : nullptr;

            if (chunk && Reaches(ring, chunk->m_bbox)) {
                if (!batch.m_count) {
                    batch.m_start = tile->m_starts[c];
                    batch.m_minIndex = static_cast<uint16_t>(c * TERRAIN_CHUNK_VERTEX_COUNT);
                }

                batch.m_count = tile->m_starts[c + 1] - batch.m_start;
                batch.m_maxIndex = static_cast<uint16_t>((c + 1) * TERRAIN_CHUNK_VERTEX_COUNT - 1);
                continue;
            }

            if (!batch.m_count) {
                continue;
            }

            if (!bound) {
                if (!tile->m_vertices->m_hasData || !tile->m_vertices->m_valid || !tile->m_indices->m_hasData || !tile->m_indices->m_valid) {
                    FillTile(tile);
                }

                CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[GxXform_World];
                C44Matrix world;
                world.d0 = tile->m_origin.x - camera.x;
                world.d1 = tile->m_origin.y - camera.y;
                world.d2 = -camera.z;
                stack.m_dirty = 1;
                stack.m_flags[stack.m_level] &= ~CGxMatrixStack::F_Identity;
                stack.m_mtx[stack.m_level] = world;
                CShaderEffect::UpdateWorldViewMatrix();
                GxPrimVertexPtr(tile->m_vertices, GxVBF_P);
                g_theGxDevicePtr->PrimIndexPtr(tile->m_indices);
                bound = true;
            }

            g_theGxDevicePtr->Draw(&batch, 1);
            batch.m_count = 0;
        }
    }
}

static void DrawRing(ShadowRing& ring, const C3Vector& camera) {
    Gather(ring);

    CGxDevice* device = g_theGxDevicePtr;
    device->RsPush();
    GxRsSet(GxRs_Culling, 0);
    GxRsSet(GxRs_Fog, 0);
    GxRsSet(GxRs_ScissorTest, 0);
    GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
    GxRsSet(GxRs_DepthTest, 1);
    GxRsSet(GxRs_DepthWrite, 1);
    GxRsSet(GxRs_DepthFunc, GxCmp_LEqual);
    GxRsSet(GxRs_ColorWrite, 0xF);
    CShaderEffect::SetTexMtx_Identity(0);

    CGxTex* oldTarget = nullptr;
    device->DeviceGetRenderTarget(GxBuffers_Color, oldTarget);
    const C44Matrix oldProjection = device->m_projection;
    const float minX = device->m_viewport.m_x.m_l;
    const float maxX = device->m_viewport.m_x.m_h;
    const float minY = device->m_viewport.m_y.m_l;
    const float maxY = device->m_viewport.m_y.m_h;
    const float minZ = device->m_viewport.m_z.m_l;
    const float maxZ = device->m_viewport.m_z.m_h;
    CGxMatrixStack& worlds = device->m_xforms[GxXform_World];
    const C44Matrix oldWorld = worlds.m_mtx[worlds.m_level];
    CGxMatrixStack& views = device->m_xforms[GxXform_View];
    const C44Matrix oldView = views.m_mtx[views.m_level];
    C44Matrix copy = oldView;
    const C44Matrix inverseView = copy.Inverse(copy.Determinant());

    // The passes that cut leaves out of their pictures are there for a shadow value alone (CShaderEffect::SelectShadowShader).
    const uint32_t oldShadowValue = CShaderEffect::s_shadowValue;
    CShaderEffect::s_shadowValue = 1;
    CShaderEffectManager::GetEffect("ShadowMapRenderSL")->SetCurrent();

    C44Matrix projection;
    GxuXformCreateOrtho(-ring.m_radius, ring.m_radius, -ring.m_radius, ring.m_radius, 1.0f, 2.0f * LIGHT_BACK, projection);
    const C44Matrix view = ViewFrom(ring, camera);
    C44Matrix translation;
    translation.d0 = -camera.x;
    translation.d1 = -camera.y;
    translation.d2 = -camera.z;

    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    device->XformSetProjection(projection);
    CShaderEffect::UpdateProjMatrix();
    device->XformSetView(view);
    device->DeviceSetRenderTarget(GxBuffers_Color, ring.m_tex, 0);
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CImVector(COLOR_WHITE_BGRA));
    const float scale[4] = { 0.0f, 0.0f, 0.0f, DEPTH_SCALE };
    device->ShaderConstantsSet(GxSh_Pixel, 0, scale, 1);
    // A model's bones lead into the camera's space: from there to the light's.
    const C44Matrix fromCamera = (inverseView * view).Transpose();
    device->ShaderConstantsSet(GxSh_Vertex, 14, &fromCamera.a0, 3);

    DrawTerrain(ring, camera);

    if (s_casters.m_groupCount) {
        C44Matrix absolute = ViewFrom(ring, C3Vector(0.0f, 0.0f, 0.0f));
        C3Vector corners[8];
        GxuXformCalcFrustumCorners(absolute, projection, corners);
        CFrustum frustum;
        frustum.CalcPlanesFromCorners(corners);
        frustum.InvertPlanes();
        frustum.SwapCorners();
        CMapObj::RenderMapObjGroupsShadowMap(s_casters.m_groups, s_casters.m_groupCount, s_casters.m_groupMatrices, translation, frustum);
    }

    if (s_casters.m_untextured.m_count || s_casters.m_textured.m_count) {
        s_casters.m_untextured.Optimize();
        s_casters.m_textured.Optimize();
        CM2Model::RenderModelBatchesShadowMap(s_casters.m_untextured, s_casters.m_textured);
    }

    CShaderEffect::SetAlphaRef(0.0f);
    CShaderEffect::s_shadowValue = oldShadowValue;
    device->RsPop();
    worlds.m_mtx[worlds.m_level] = oldWorld;
    worlds.m_dirty = 1;
    GxXformSetViewport(minX, maxX, minY, maxY, minZ, maxZ);
    device->XformSetView(oldView);
    device->DeviceSetRenderTarget(GxBuffers_Color, oldTarget, 0);
    device->XformSetProjection(oldProjection);
    CShaderEffect::UpdateProjMatrix();
}

// --- Where the rings lie ----------------------------------------------------------------------------------------------

static void RingTexture(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
}

static bool SizeRing(ShadowRing& ring, int32_t size, float radius) {
    if (ring.m_tex && (ring.m_size != size || ring.m_radius != radius)) {
        GxTexDestroy(ring.m_tex);
        ring.m_tex = nullptr;
    }

    if (ring.m_tex) {
        return true;
    }

    CGxTexFlags flags;
    flags.m_filter = GxTex_Nearest;
    flags.m_wrapU = 0;
    flags.m_wrapV = 0;
    flags.m_renderTarget = 1;
    ring.m_drawn = false;
    ring.m_size = size;
    ring.m_radius = radius;
    return GxTexCreate(GxTex_2d, size, size, 0, GxTex_R32F, GxTex_R32F, flags, nullptr, RingTexture, "WorldShadow", ring.m_tex) && ring.m_tex;
}

static Axis Normalized(double x, double y, double z) {
    const double inv = 1.0 / std::sqrt(x * x + y * y + z * z);
    return { x * inv, y * inv, z * inv };
}

static Axis Cross(const Axis& a, const Axis& b) {
    return Normalized(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

static bool LightDirection(Axis& away) {
    const C3Vector& dir = CMap::s_mapLight->m_light.m_dir;
    const double length = std::sqrt(static_cast<double>(dir.x) * dir.x + static_cast<double>(dir.y) * dir.y + static_cast<double>(dir.z) * dir.z);

    if (!(length > 1.0e-6)) {
        return false;
    }

    away = { dir.x / length, dir.y / length, dir.z / length };

    if (away.z > -LOWEST) {
        const double flat = std::sqrt(away.x * away.x + away.y * away.y);

        if (flat < 1.0e-6) {
            return false;
        }

        const double wide = std::sqrt(1.0 - LOWEST * LOWEST) / flat;
        away = { away.x * wide, away.y * wide, -LOWEST };
    }

    return true;
}

static void PlaceRing(ShadowRing& ring, const Axis& away, const C3Vector& middle) {
    ring.m_away = away;
    ring.m_right = Cross(std::fabs(away.z) > 0.9999 ? Axis{ 0.0, 1.0, 0.0 } : Axis{ 0.0, 0.0, 1.0 }, away);
    ring.m_up = Cross(away, ring.m_right);
    const double texel = 2.0 * ring.m_radius / ring.m_size;
    ring.m_atRight = std::floor(ring.m_right.Along(middle) / texel) * texel;
    ring.m_atUp = std::floor(ring.m_up.Along(middle) / texel) * texel;
    ring.m_atAway = ring.m_away.Along(middle);
    ring.m_drawn = true;
    ring.m_frame = s_frame;
}

static const wxl_gx_vk_backend* Backend() {
    if (!g_theGxDevicePtr || g_theGxDevicePtr->m_api != GxApi_Vulkan) {
        return nullptr;
    }

    const CGxDeviceVk* device = static_cast<CGxDeviceVk*>(g_theGxDevicePtr);
    const wxl_gx_vk_backend* vk = device->m_vk;

    if (!device->m_vkMade || vk->struct_size < offsetof(wxl_gx_vk_backend, world_mark) + sizeof(vk->world_mark) || !vk->world_mark || !vk->world_shadow) {
        return nullptr;
    }

    return vk;
}

static void Mark(uint32_t kind) {
    if (const wxl_gx_vk_backend* vk = Backend()) {
        static const uint32_t s_marks[4] = { WXL_GX_VK_MARK_SUN, WXL_GX_VK_MARK_INDOORS, WXL_GX_VK_MARK_GRASS, WXL_GX_VK_MARK_GROUND };
        vk->world_mark(s_marks[kind]);
    }
}

static void MarkOff() {
    CShadowCache::s_markCallback = nullptr;

    if (const wxl_gx_vk_backend* vk = Backend()) {
        vk->world_mark(WXL_GX_VK_MARK_OFF);
    }
}

// The part of a shadow's strength left at night: the moon is most of the light there is, and streets would go black.
static const float MOON_STRENGTH = 0.6f;

static float Smooth(float low, float high, float value) {
    const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static float Strength() {
    const float hour = DayNight::GetInfo()->m_dayProgression * 24.0f;
    const float night = std::max(Smooth(20.0f, 22.0f, hour), 1.0f - Smooth(4.5f, 6.5f, hour));
    return std::clamp(s_cvStrength->m_floatValue, 0.0f, 1.0f) * WorldSunShare() * (1.0f - (1.0f - MOON_STRENGTH) * night);
}

static void AllocCasters() {
    if (s_casters.m_groups) {
        return;
    }

    s_casters.m_groups = new CMapObjGroup*[0x800];
    s_casters.m_groupMatrices = new C44Matrix*[0x800];
    s_casters.m_untextured.m_maxCount = 0x2000;
    s_casters.m_untextured.m_batches = new CModelBatch[0x2000];
    s_casters.m_textured.m_maxCount = 0x2000;
    s_casters.m_textured.m_batches = new CModelBatch[0x2000];
}

static void Release() {
    for (ShadowRing& ring : s_rings) {
        if (ring.m_tex) {
            GxTexDestroy(ring.m_tex);
            ring.m_tex = nullptr;
        }
    }

    for (int32_t i = 0; i < MAP_AREA_COUNT; i++) {
        DropTile(i);
    }
}

bool WorldShadowIsOn() {
    return s_on;
}

bool WorldShadowUpdate() {
    const int32_t level = s_cvShadow ? std::clamp(s_cvShadow->m_intValue, 0, 3) : 0;
    const bool on = level && CMap::s_mapLight && Backend();
    s_shown = false;

    if (on != s_on) {
        s_on = on;
        // The painted shadows are in the terrain's blended textures: they are made again without them, or with them.
        CMapRenderChunk::SetDirty();

        if (!on) {
            Release();
            MarkOff();
        }
    }

    Axis away;

    if (!on) {
        return false;
    }

    // No light to cast a shadow, between the sun's setting and the moon's rising.
    if (Strength() <= 0.0f || !LightDirection(away)) {
        return true;
    }

    AllocCasters();
    s_frame++;

    const ShadowLevel& set = s_levels[level - 1];
    C3Vector camera;
    CGWorldFrame::GetCameraPosition(&camera);
    C3Vector viewer = camera;

    if (CGCamera* active = CGWorldFrame::GetActiveCamera()) {
        CGObject_C* object = ClntObjMgrObjectPtr(active->m_targetGUID, TYPE_OBJECT, __FILE__, __LINE__);

        if (object && (object->GetPosition() - camera).SquaredMag() < 30.0f * 30.0f) {
            viewer = object->GetPosition();
        }
    }

    // The second ring lies before the camera, where it is looked at from.
    const CGxMatrixStack& views = g_theGxDevicePtr->m_xforms[GxXform_View];
    const C44Matrix& view = views.m_mtx[views.m_level];
    const C3Vector ahead(view.a2, view.b2, view.c2);
    const bool made = UpdateTiles();
    bool farDrawn = false;

    for (uint32_t i = 0; i < MAX_RINGS; i++) {
        ShadowRing& ring = s_rings[i];

        if (!SizeRing(ring, set.m_size, set.m_radius[i])) {
            return true;
        }

        const C3Vector middle = i == 0 ? viewer : i == 1 ? camera + ahead * (ring.m_radius * 0.6f) : camera;
        bool draw = !ring.m_drawn;

        if (!draw) {
            const double side = std::fabs(ring.m_right.Along(middle) - ring.m_atRight);
            const double over = std::fabs(ring.m_up.Along(middle) - ring.m_atUp);
            const double off = std::max(side, over);
            // The far ones in turn, never two in a frame, unless the viewer is somewhere else altogether.
            draw = off > ring.m_radius * 0.8f;

            if (!draw && !farDrawn) {
                const bool turned = ring.m_away.x * away.x + ring.m_away.y * away.y + ring.m_away.z * away.z < 1.0 - 1.0e-8;
                draw = s_frame - ring.m_frame >= s_refresh[i] || off > ring.m_radius * 0.08f || turned || made;
            }
        }

        if (draw) {
            farDrawn = farDrawn || i >= 2;
            PlaceRing(ring, away, middle);
            DrawRing(ring, camera);
        }
    }

    s_shown = true;
    CShadowCache::s_markCallback = Mark;
    Mark(0);
    return true;
}

bool WorldShadowGetRings(WorldShadowRings& rings) {
    if (!s_shown) {
        return false;
    }

    C3Vector camera;
    CGWorldFrame::GetCameraPosition(&camera);
    rings.count = MAX_RINGS;

    for (uint32_t i = 0; i < MAX_RINGS; i++) {
        const ShadowRing& ring = s_rings[i];
        const C44Matrix view = ViewFrom(ring, camera);
        const float half = 0.5f / ring.m_radius;
        // Direct3D 9 puts a pixel's middle on whole numbers and a texel's half a texel further.
        const float middle = 0.5f + 0.5f / ring.m_size;
        const float bias = 0.03f + ring.m_radius / ring.m_size;
        const float rows[3][4] = {
            { view.a0 * half, view.b0 * half, view.c0 * half, view.d0 * half + middle },
            { -view.a1 * half, -view.b1 * half, -view.c1 * half, middle - view.d1 * half },
            { view.a2 * DEPTH_SCALE, view.b2 * DEPTH_SCALE, view.c2 * DEPTH_SCALE, (view.d2 - bias) * DEPTH_SCALE },
        };
        rings.tex[i] = ring.m_tex;
        memcpy(rings.rows[i], rows, sizeof(rows));
    }

    return true;
}

void WorldShadowDraw() {
    if (!s_on) {
        return;
    }

    MarkOff();
    WorldShadowRings rings;
    const wxl_gx_vk_backend* vk = Backend();

    if (!vk || !WorldShadowGetRings(rings)) {
        return;
    }

    wxl_gx_vk_shadow out = {};

    if (!static_cast<CGxDeviceVk*>(g_theGxDevicePtr)->WorldRays(out.corner, out.across, out.down, out.depth)) {
        return;
    }

    const CM2Light& light = CMap::s_mapLight->m_light;
    const DNFogInfo& fog = DayNight::GetInfo()->m_fog;
    const C3Vector travel(static_cast<float>(s_rings[0].m_away.x), static_cast<float>(s_rings[0].m_away.y), static_cast<float>(s_rings[0].m_away.z));
    out.struct_size = sizeof(out);
    out.strength = Strength();
    out.quality = std::clamp(s_cvShadow->m_intValue, 1, 3) - 1;
    out.debug = std::clamp(s_cvDebug->m_intValue, 0, 2);
    memcpy(out.travel, &travel, sizeof(out.travel));
    memcpy(out.ambient, &light.m_ambColor, sizeof(out.ambient));
    memcpy(out.diffuse, &light.m_dirColor, sizeof(out.diffuse));
    out.fog[0] = fog.m_start;
    out.fog[1] = fog.m_end;
    out.fog[2] = fog.m_density;
    out.rings = rings.count;

    for (uint32_t i = 0; i < rings.count; i++) {
        out.ring_tex[i] = rings.tex[i];
    }

    memcpy(out.ring_rows, rings.rows, sizeof(out.ring_rows));
    vk->world_shadow(&out);
}

#else

bool WorldShadowIsOn() {
    return false;
}

bool WorldShadowUpdate() {
    return false;
}

void WorldShadowDraw() {
}

bool WorldShadowGetRings(WorldShadowRings& rings) {
    return false;
}

#endif
