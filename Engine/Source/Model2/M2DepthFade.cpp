// SPDX-License-Identifier: GPL-3.0-or-later
// The depth fade spike (M2DepthFade.h).

#include "Engine/Source/Model2/M2DepthFade.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/CGxDevice/CGxShader.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Gx/GxBuiltInShaders.h"
#include "Engine/Source/Model2/M2Data.h"
#include "Engine/Source/Model2/M2DepthFadeRule.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"

namespace M2DepthFade {

namespace {

constexpr const char* LOG_FILE = "Logs/M2Particles.log";
constexpr const char* PIXEL_NAME = "M2DepthDebug";
constexpr const char* PIXEL_PATH = "Shaders\\Pixel";
constexpr const char* PIXEL_FILE = "Shaders\\Pixel\\ps_3_0\\M2DepthDebug.bls";
constexpr uint32_t ROW_REGISTER = 30;  // DepthDebugPixel.hlsl's DepthRow

M2DepthFadeRule::Mode s_mode = M2DepthFadeRule::MODE_OFF;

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

CGxShader* Shader() {
    static bool tried = false;
    static CGxShader* shader = nullptr;
    if (!tried) {
        tried = true;
        shader = MakeShader();
    }
    return shader;
}

}

void Override(const M2Material* material) {
    if (!material || !CShaderEffect::s_enableShaders ||
        !M2DepthFadeRule::Debugs(s_mode, g_theGxDevicePtr->m_api == GxApi_Vulkan, material->m_blendMode)) {
        return;
    }
    CGxShader* shader = Shader();
    if (!shader) {
        return;
    }
    const CRect& window = g_theGxDevicePtr->m_curWindowRect;
    const C44Matrix& projection = g_theGxDevicePtr->m_projNative;
    M2DepthFadeRule::Row row = M2DepthFadeRule::DepthRow(projection.c2, projection.d2, window.maxX - window.minX, window.maxY - window.minY);
    g_theGxDevicePtr->RsSet(GxRs_PixelShader, shader);
    GxShaderConstantsSet(GxSh_Pixel, ROW_REGISTER, &row.x, 1);
}

void SetMode(int32_t mode) {
    s_mode = M2DepthFadeRule::Clamped(mode);
}

}
