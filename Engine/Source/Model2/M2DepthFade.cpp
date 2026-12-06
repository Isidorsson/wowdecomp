// SPDX-License-Identifier: GPL-3.0-or-later
// The depth fade (M2DepthFade.h).

#include "Engine/Source/Model2/M2DepthFade.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/CGxDevice/CGxShader.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Gx/GxBuiltInShaders.h"
#include "Engine/Source/Model2/CM2SceneRender.h"
#include "Engine/Source/Model2/M2Data.h"
#include "Engine/Source/Model2/M2DepthFadeRule.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"

namespace M2DepthFade {

namespace {

constexpr const char* LOG_FILE = "Logs/M2Particles.log";
constexpr const char* PIXEL_NAME = "M2DepthDebug";
constexpr const char* PIXEL_PATH = "Shaders\\Pixel";
constexpr const char* PIXEL_FILE = "Shaders\\Pixel\\ps_3_0\\M2DepthDebug.bls";
constexpr uint32_t ROW_REGISTER = 30;  // DepthDebugPixel.hlsl's DepthRow

M2DepthFadeRule::Mode s_mode = M2DepthFadeRule::MODE_OFF;
float s_scale = 1.0f;
float s_exponent = 1.0f;
M2DepthFadeRule::Models s_models = M2DepthFadeRule::MODELS_WORLD;
const CM2Scene* s_worldScene = nullptr;

#if defined(M2_PARTICLE_LAYER_PROGRAMS)
using BYTE = unsigned char;
#include "kDepthDebugPixel.h"

GxShaderCode PixelCode(uint32_t) {
    return { kDepthDebugPixel, static_cast<uint32_t>(sizeof(kDepthDebugPixel)) };
}
#endif

CGxShader* MakeShader() {
#if defined(M2_PARTICLE_LAYER_PROGRAMS)
    GxRegisterBuiltInShader(PIXEL_FILE, PixelCode);
    CGxShader* shader = nullptr;
    g_theGxDevicePtr->ShaderCreate(&shader, GxSh_Pixel, PIXEL_PATH, PIXEL_NAME, 1);
    if (shader && shader->m_code.Count()) {
        Blizzard::Log::Printf(1, LOG_FILE, "depth fade: the depth debug program is made\n");
        return shader;
    }
    Blizzard::Log::Printf(1, LOG_FILE, "depth fade: no depth debug program (pixel profile %d)\n", g_theGxDevicePtr->m_caps.m_shaderTargets[GxSh_Pixel]);
#else
    Blizzard::Log::Printf(1, LOG_FILE, "depth fade: the client was built without fxc: no depth debug program\n");
#endif
    return nullptr;
}

CGxShader* DebugShader() {
    static bool tried = false;
    static CGxShader* shader = nullptr;
    if (!tried) {
        tried = true;
        shader = MakeShader();
    }
    return shader;
}

M2DepthFadeRule::Row SceneDepthRow() {
    const CRect& window = g_theGxDevicePtr->m_curWindowRect;
    const C44Matrix& projection = g_theGxDevicePtr->m_projNative;
    const CRange& depth = g_theGxDevicePtr->m_viewport.m_z;
    return M2DepthFadeRule::DepthRow(projection.c2, projection.d2, window.maxX - window.minX, window.maxY - window.minY, depth.m_l, depth.m_h);
}

void DrawDebug(const M2Material* material, bool vulkan) {
    if (!M2DepthFadeRule::Debugs(s_mode, vulkan, material->m_blendMode)) {
        return;
    }
    CGxShader* shader = DebugShader();
    if (!shader) {
        return;
    }
    M2DepthFadeRule::Row row = SceneDepthRow();
    g_theGxDevicePtr->RsSet(GxRs_PixelShader, shader);
    GxShaderConstantsSet(GxSh_Pixel, ROW_REGISTER, &row.x, 1);
}

}

bool Begin(const CM2SceneRender* render, bool conformed) {
    if (s_mode == M2DepthFadeRule::MODE_OFF || !CShaderEffect::s_enableShaders || !render || !render->m_curMaterial) {
        return false;
    }
    const M2Material* material = render->m_curMaterial;
    const bool vulkan = g_theGxDevicePtr->m_api == GxApi_Vulkan;
    if (s_mode == M2DepthFadeRule::MODE_DEBUG) {
        if (!conformed) {
            DrawDebug(material, vulkan);
        }
        return false;
    }

    M2DepthFadeRule::Batch batch;
    batch.mode = s_mode;
    batch.vulkan = vulkan;
    batch.pass = render->m_pass;
    batch.gxBlend = s_blendModes[render->m_pass][material->m_blendMode];
    batch.depthOnly = (render->m_curElement->m_flags & M2Element::FLAGS::DEPTH_ONLY) != 0;
    batch.writesDepth = !(material->m_flags & M2Material::FLAGS::NO_DEPTH_WRITE);
    batch.worldScene = s_worldScene && render->m_scene == s_worldScene;
    batch.conformed = conformed;
    // The path's folder is looked at last, for the batches that pass the rest.
    batch.modelFades = true;
    if (!M2DepthFadeRule::Fades(batch) || !M2DepthFadeRule::ModelFades(render->m_curModel->m_shared->m_fileName, s_models)) {
        return false;
    }

    M2DepthFadeRule::Share share;
    M2DepthFadeRule::ShareOf(batch.gxBlend, share);
    const M2DepthFadeRule::Rows rows = M2DepthFadeRule::FadeRows(SceneDepthRow(), s_scale, s_exponent, share);
    return GxDepthFadeSet(&rows.depth.x);
}

void End() {
    GxDepthFadeSet(nullptr);
}

void SetMode(int32_t mode) {
    s_mode = M2DepthFadeRule::Clamped(mode);
}

void SetScale(float scale) {
    s_scale = M2DepthFadeRule::ClampedScale(scale);
}

void SetExponent(float exponent) {
    s_exponent = M2DepthFadeRule::ClampedExponent(exponent);
}

void SetModels(int32_t models) {
    s_models = M2DepthFadeRule::ClampedModels(models);
}

void SetWorldScene(const CM2Scene* scene) {
    s_worldScene = scene;
}

}
