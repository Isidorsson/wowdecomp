// SPDX-License-Identifier: GPL-3.0-or-later
// Device side of the ground conform (see M2GroundConform.h).

#include "Engine/Source/Model2/M2GroundConform.h"

#include <cstring>
#include <unordered_set>
#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/CGxDevice/CGxShader.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Gx/GxBuiltInShaders.h"
#include "Engine/Source/Model2/CM2SceneRender.h"
#include "Engine/Source/Model2/M2Data.h"
#include "Engine/Source/Model2/M2GroundConformRule.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"
#include "Engine/Source/Tempest/CBoundingBox.h"
#include "Engine/Source/Tempest/CImVector.h"

namespace M2GroundConform {

namespace {

using M2GroundConformRule::Composite;
using M2GroundConformRule::Skip;

constexpr const char* LOG_FILE = "Logs/M2GroundConform.log";
constexpr const char* PROGRAM_NAME = "M2GroundConform";
constexpr const char* VERTEX_PATH = "Shaders\\Vertex";
constexpr const char* VERTEX_FILE = "Shaders\\Vertex\\vs_3_0\\M2GroundConform.bls";
constexpr const char* PIXEL_PATH = "Shaders\\Pixel";
constexpr const char* PIXEL_FILE = "Shaders\\Pixel\\ps_3_0\\M2GroundConform.bls";
constexpr uint32_t PROJECTION_REGISTER = 2; // the client's projection rows, c2-c5
constexpr uint32_t PIXEL_REGISTER = 20; // GroundConformPixel.hlsl's rows, c20-c25
constexpr uint32_t PIXEL_ROWS = 6;

bool s_on = false;
float s_flatness = 0.05f;
float s_reach = 2.5f;
uint32_t s_resolution = 512;
const CM2Scene* s_worldScene = nullptr;
std::unordered_set<const CM2Shared*> s_told;

struct Programs {
    bool tried = false;
    CGxShader* vertex = nullptr;
    CGxShader* pixel = nullptr;
} s_programs;

struct Target {
    CGxTex* texture = nullptr;
    uint32_t size = 0;
} s_target;

// State carried from Begin to End for the batch in flight.
struct Pending {
    M2GroundConformRule::Passes passes;
    Composite composite = Composite::NONE;
    CGxTex* sceneTarget = nullptr;
    CBoundingBox viewport;
} s_pending;

#if defined(M2_PARTICLE_LAYER_PROGRAMS)
using BYTE = unsigned char;
#include "kGroundConformVertex.h"
#include "kGroundConformPixel.h"

GxShaderCode VertexCode(uint32_t) {
    return { kGroundConformVertex, static_cast<uint32_t>(sizeof(kGroundConformVertex)) };
}

GxShaderCode PixelCode(uint32_t) {
    return { kGroundConformPixel, static_cast<uint32_t>(sizeof(kGroundConformPixel)) };
}

CGxShader* MakeShader(EGxShTarget target, const char* path, const char* file, GxShaderCodeFor code) {
    GxRegisterBuiltInShader(file, code);
    CGxShader* shader = nullptr;
    g_theGxDevicePtr->ShaderCreate(&shader, target, path, PROGRAM_NAME, 1);
    return shader && shader->m_code.Count() ? shader : nullptr;
}
#endif

bool ProgramsReady() {
    if (s_programs.tried) {
        return s_programs.vertex && s_programs.pixel;
    }
    s_programs.tried = true;
#if defined(M2_PARTICLE_LAYER_PROGRAMS)
    s_programs.vertex = MakeShader(GxSh_Vertex, VERTEX_PATH, VERTEX_FILE, VertexCode);
    s_programs.pixel = MakeShader(GxSh_Pixel, PIXEL_PATH, PIXEL_FILE, PixelCode);
    Blizzard::Log::Printf(1, LOG_FILE, "ground conform: programs %s\n", s_programs.vertex && s_programs.pixel ? "made" : "refused by the device");
#else
    Blizzard::Log::Printf(1, LOG_FILE, "ground conform: the client was built without fxc: no programs\n");
#endif
    return s_programs.vertex && s_programs.pixel;
}

void TargetUpdate(EGxTexCommand, uint32_t, uint32_t, uint32_t, uint32_t, void*, uint32_t&, const void*&) {
}

CGxTex* TargetTexture() {
    if (s_target.texture && s_target.size == s_resolution) {
        return s_target.texture;
    }
    if (s_target.texture) {
        GxTexDestroy(s_target.texture);
        s_target.texture = nullptr;
    }
    CGxTexFlags flags(GxTex_Linear, 0, 0, 0, 0, 1);
    GxTexCreate(GxTex_2d, s_resolution, s_resolution, 0, GxTex_Argb8888, GxTex_Argb8888, flags, nullptr, TargetUpdate, PROGRAM_NAME, s_target.texture);
    s_target.size = s_target.texture ? s_resolution : 0;
    return s_target.texture;
}

const char* SkipName(Skip skip) {
    switch (skip) {
    case Skip::NONE:
        return "conformed";
    case Skip::NOT_FLAT:
        return "skipped, bounds too thick";
    case Skip::TOO_SMALL:
        return "skipped, too narrow";
    case Skip::NOT_AT_BASE:
        return "skipped, not on the base attachment";
    case Skip::TILTED:
        return "skipped, tilted";
    default:
        return "skipped";
    }
}

M2GroundConformRule::Model ModelOf(const CM2SceneRender* render) {
    const CM2Model* model = render->m_curModel;
    return { model->m_shared->m_fileName, model->m_shared->m_data->m_bounds.m_extent, model->m_matrixF4, render->m_scene->m_view,
        model->m_attachParent != nullptr, model->m_attachmentId, s_flatness };
}

// Batch checks run before the model's Verdict because they cost nothing.
bool Conforms(const CM2SceneRender* render, uint32_t gxBlend) {
    const M2Element* element = render->m_curElement;
    M2GroundConformRule::Batch batch;
    batch.on = s_on;
    batch.vulkan = g_theGxDevicePtr->m_api == GxApi_Vulkan;
    batch.worldScene = s_worldScene && render->m_scene == s_worldScene;
    batch.gxBlend = gxBlend;
    batch.writesDepth = !(render->m_curMaterial->m_flags & M2Material::FLAGS::NO_DEPTH_WRITE);
    batch.depthOnly = (element->m_flags & M2Element::FLAGS::DEPTH_ONLY) != 0;
    batch.liquidClip = (element->m_flags & M2Element::FLAGS::LIQUID_CLIP) != 0;
    batch.skip = Skip::NONE;
    if (!M2GroundConformRule::Conforms(batch)) {
        return false;
    }
    batch.skip = M2GroundConformRule::Verdict(ModelOf(render));
    if (batch.skip != Skip::NOT_SPELL && s_told.insert(render->m_curModel->m_shared).second) {
        Blizzard::Log::Printf(1, LOG_FILE, "ground conform: %s: %s\n", render->m_curModel->m_shared->m_fileName, SkipName(batch.skip));
    }
    return batch.skip == Skip::NONE;
}

void DrawOffscreen(CGxTex* target) {
    s_pending.viewport = g_theGxDevicePtr->m_viewport;
    g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Color, s_pending.sceneTarget);
    g_theGxDevicePtr->RsPush();
    GxRsSet(GxRs_DepthTest, 0);
    GxRsSet(GxRs_DepthWrite, 0);
    GxRsSet(GxRs_ScissorTest, 0);
    GxRsSet(GxRs_Culling, 0);
    GxRenderTargetSet(GxBuffers_Color, target, 0);
    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    GxSceneClear(GxBufferBit_Color, CImVector(0, 0, 0, 0));
    GxShaderConstantsSet(GxSh_Vertex, PROJECTION_REGISTER, &s_pending.passes.projection.a0, 4);
}

void RestoreScene() {
    GxRenderTargetSet(GxBuffers_Color, s_pending.sceneTarget, 0);
    const CBoundingBox& v = s_pending.viewport;
    GxXformSetViewport(v.m_x.m_l, v.m_x.m_h, v.m_y.m_l, v.m_y.m_h, v.m_z.m_l, v.m_z.m_h);
    g_theGxDevicePtr->RsPop();
    CShaderEffect::UpdateProjMatrix();
}

// Constants for GroundConformPixel.hlsl, in register order c20-c25.
void PixelRows(float (&rows)[PIXEL_ROWS * 4]) {
    const CRect& window = g_theGxDevicePtr->m_curWindowRect;
    const C44Matrix& projection = g_theGxDevicePtr->m_projNative;
    const CRange& depth = g_theGxDevicePtr->m_viewport.m_z;
    const M2DepthFadeRule::Row row = M2DepthFadeRule::DepthRow(projection.c2, projection.d2, window.maxX - window.minX, window.maxY - window.minY, depth.m_l, depth.m_h);
    const M2GroundConformRule::Passes& passes = s_pending.passes;
    const float fades[4] = { M2GroundConformRule::FACING_NONE, 1.0f / (M2GroundConformRule::FACING_FULL - M2GroundConformRule::FACING_NONE),
        1.0f / M2GroundConformRule::END_SPAN, static_cast<float>(static_cast<int32_t>(s_pending.composite) - 1) };
    memcpy(&rows[0], &row.x, 4 * sizeof(float));
    memcpy(&rows[4], &passes.frame.a0, 12 * sizeof(float));
    const float up[4] = { passes.up.x, passes.up.y, passes.up.z, 0.0f };
    memcpy(&rows[16], up, sizeof(up));
    memcpy(&rows[20], fades, sizeof(fades));
}

void DrawBox() {
    static uint16_t s_indices[36];
    for (uint16_t i = 0; i < 36; i++) {
        s_indices[i] = i;
    }
    const M2GroundConformRule::Passes& passes = s_pending.passes;
    GxPrimLockVertexPtrs(passes.vertexCount, passes.corners, sizeof(C3Vector), nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0);
    GxDrawLockedElements(GxPrim_Triangles, passes.vertexCount, s_indices);
    GxPrimUnlockVertexPtrs();
}

// c20-c25 belong to the client's pixel programs too, so their values are put back once the box is drawn.
void LayOverScene() {
    float saved[PIXEL_ROWS * 4];
    memcpy(saved, g_theGxDevicePtr->ShaderConstantsLock(GxSh_Pixel) + PIXEL_REGISTER * 4, sizeof(saved));
    float rows[PIXEL_ROWS * 4];
    PixelRows(rows);
    GxShaderConstantsSet(GxSh_Pixel, PIXEL_REGISTER, rows, PIXEL_ROWS);

    g_theGxDevicePtr->RsPush();
    GxRsSet(GxRs_VertexShader, s_programs.vertex);
    GxRsSet(GxRs_PixelShader, s_programs.pixel);
    GxRsSet(GxRs_Texture0, s_target.texture);
    GxRsSet(GxRs_BlendingMode, static_cast<int32_t>(M2GroundConformRule::CompositeBlend(s_pending.composite)));
    GxRsSet(GxRs_DepthTest, 0);
    GxRsSet(GxRs_DepthWrite, 0);
    GxRsSet(GxRs_Culling, 0);
    GxRsSet(GxRs_ColorWrite, 15);
    GxRsSet(GxRs_Fog, 0);
    GxRsSet(GxRs_ClipPlaneMask, 0);
    GxRsSet(GxRs_AlphaRef, 0);
    DrawBox();
    g_theGxDevicePtr->RsPop();

    GxShaderConstantsSet(GxSh_Pixel, PIXEL_REGISTER, saved, PIXEL_ROWS);
}

}

bool Begin(const CM2SceneRender* render) {
    if (!s_on || !CShaderEffect::s_enableShaders || !render || !render->m_curMaterial) {
        return false;
    }
    const uint32_t gxBlend = s_blendModes[render->m_pass][render->m_curMaterial->m_blendMode];
    if (!Conforms(render, gxBlend) || !ProgramsReady()) {
        return false;
    }
    CGxTex* target = TargetTexture();
    const CM2Model* model = render->m_curModel;
    if (!target || !M2GroundConformRule::Build(model->m_shared->m_data->m_bounds.m_extent, model->m_matrixF4, s_reach, s_pending.passes) ||
        !s_pending.passes.vertexCount) {
        return false;
    }
    s_pending.composite = M2GroundConformRule::CompositeOf(gxBlend);
    DrawOffscreen(target);
    return true;
}

void End() {
    RestoreScene();
    LayOverScene();
}

void SetOn(bool on) {
    s_on = on;
}

void SetFlatness(float flatness) {
    s_flatness = M2GroundConformRule::ClampedFlatness(flatness);
}

void SetReach(float reach) {
    s_reach = M2GroundConformRule::ClampedReach(reach);
}

void SetResolution(int32_t resolution) {
    s_resolution = M2GroundConformRule::ClampedResolution(resolution);
}

void SetWorldScene(const CM2Scene* scene) {
    s_worldScene = scene;
    s_told.clear();
}

}
