// SPDX-License-Identifier: GPL-3.0-or-later
// The edge fade drawn (M2EdgeFadeDraw.h).

#include "Engine/Source/Model2/M2EdgeFadeDraw.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/CGxDevice/CGxShader.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Gx/GxBuiltInShaders.h"
#include "Engine/Source/Model2/CM2SceneRender.h"
#include "Engine/Source/Model2/M2Data.h"
#include "Engine/Source/Model2/M2EdgeFade.h"
#include "Engine/Source/Model2/M2EdgeFadeRule.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"
#include "Engine/Source/ShaderEffect/ShaderEffectManager.h"
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace M2EdgeFadeDraw {

namespace {

constexpr const char* LOG_FILE = "Logs/Model2.log";
constexpr size_t NAME_ROOM = 256;   // CM2Shared::GetEffect's

#if defined(M2_PARTICLE_LAYER_PROGRAMS)
using BYTE = unsigned char;
#include "EdgeFadePrograms.h"

static_assert(sizeof(kEdgeFadeT1) / sizeof(kEdgeFadeT1[0]) == M2EdgeFadeRule::PROGRAMS, "a program for every distinct permutation");

GxShaderCode T1Code(uint32_t permutation) {
    return kEdgeFadeT1[M2EdgeFadeRule::ProgramIndex(permutation)];
}

GxShaderCode T1T2Code(uint32_t permutation) {
    return kEdgeFadeT1T2[M2EdgeFadeRule::ProgramIndex(permutation)];
}

GxShaderCode EnvCode(uint32_t permutation) {
    return kEdgeFadeEnv[M2EdgeFadeRule::ProgramIndex(permutation)];
}

constexpr bool HAS_PROGRAMS = true;
#else
GxShaderCode T1Code(uint32_t) {
    return {};
}

GxShaderCode T1T2Code(uint32_t) {
    return {};
}

GxShaderCode EnvCode(uint32_t) {
    return {};
}

constexpr bool HAS_PROGRAMS = false;
#endif

enum class State { Untried, Made, Refused };

// Our stand-in for one stock vertex program, by M2EdgeFadeRule::Kind.
struct Program {
    const char* name;
    const char* file;
    GxShaderCodeFor code;
    State state = State::Untried;
};

Program s_programs[] = {
    { "M2EdgeFadeT1", "Shaders\\Vertex\\vs_3_0\\M2EdgeFadeT1.bls", T1Code },
    { "M2EdgeFadeT1T2", "Shaders\\Vertex\\vs_3_0\\M2EdgeFadeT1T2.bls", T1T2Code },
    { "M2EdgeFadeEnv", "Shaders\\Vertex\\vs_3_0\\M2EdgeFadeEnv.bls", EnvCode },
};

M2EdgeFadeRule::Mode s_mode = M2EdgeFadeRule::MODE_ON;

// Every effect of ours and the fade it draws. Effects live as long as the client.
std::unordered_map<const CShaderEffect*, M2EdgeFade::Fade> s_fades;

// Whether the device takes programs of ours beside the client's ps_3_0 ones.
bool DeviceTakesPrograms() {
    const CGxCaps& caps = g_theGxDevicePtr->m_caps;
    return HAS_PROGRAMS && CShaderEffect::s_enableShaders && caps.m_shaderTargets[GxSh_Vertex] == GxShVS_vs_3_0
        && caps.m_shaderTargets[GxSh_Pixel] == GxShPS_ps_3_0;
}

bool VertexProgramsLoaded(CShaderEffect* effect) {
    for (CGxShader* shader : effect->m_vertexShaders) {
        if (!shader || !shader->m_code.Count()) {
            return false;
        }
    }
    return true;
}

uint32_t Bits(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// Our effect of the stock effect's pixel program and fixed-function pass under name, made when missing.
CShaderEffect* MakeEffect(const char* name, const Program& program, const char* pixel, const CShaderEffect& stock) {
    CShaderEffect* effect = CShaderEffectManager::GetEffect(name);
    if (effect) {
        return effect;
    }
    effect = CShaderEffectManager::CreateEffect(name);
    effect->InitEffect(program.name, pixel);
    if (stock.m_fixedFuncPassCount) {
        effect->InitFixedFuncPass(stock.m_colorOps, stock.m_alphaOps, stock.m_fixedFuncPassCount);
    }
    return effect;
}

// The first effect of a program tells whether the device loads it.
bool Settle(Program& program, CShaderEffect* effect) {
    if (program.state == State::Untried) {
        program.state = VertexProgramsLoaded(effect) ? State::Made : State::Refused;
        Blizzard::Log::Printf(1, LOG_FILE, "edge fade: %s %s\n", program.name, program.state == State::Made ? "made" : "not loaded by the device");
    }
    return program.state == State::Made;
}

// The effect a batch of the stock effect and fade draws with: ours, or the stock one when we cannot draw it.
CShaderEffect* EdgeEffect(CShaderEffect* stock, const M2EdgeFade::Fade& fade) {
    const char* pixel = nullptr;
    const M2EdgeFadeRule::Kind kind = M2EdgeFadeRule::KindOf(stock->m_key.m_str, &pixel);
    if (kind == M2EdgeFadeRule::KIND_NONE) {
        return stock;
    }

    Program& program = s_programs[kind];
    if (program.state == State::Untried && !DeviceTakesPrograms()) {
        program.state = State::Refused;
        Blizzard::Log::Printf(1, LOG_FILE, "edge fade: %s needs vs_3_0 and ps_3_0 programs of ours\n", program.name);
    }
    if (program.state == State::Refused) {
        return stock;
    }
    GxRegisterBuiltInShader(program.file, program.code);

    char name[NAME_ROOM];
    std::snprintf(name, sizeof(name), "%s%s#%08X%08X%08X%02X", program.name, pixel, Bits(fade.start), Bits(fade.scale), Bits(fade.exponent), fade.flags);
    CShaderEffect* effect = MakeEffect(name, program, pixel, *stock);
    if (!Settle(program, effect)) {
        return stock;
    }
    s_fades[effect] = fade;
    return effect;
}

}

void SubstituteEffects(CM2Shared* shared, uint32_t view) {
    M2EdgeFade::Carried carried;
    if (s_mode == M2EdgeFadeRule::MODE_OFF || !shared->m_effects || !shared->m_data
        || !M2EdgeFade::Find(reinterpret_cast<const uint8_t*>(shared->m_data), shared->m_fileSize, carried)) {
        return;
    }

    uint32_t faded = 0;
    uint32_t stock = 0;
    for (uint32_t i = 0; i < shared->m_skinData->m_batches.m_count; i++) {
        const M2EdgeFade::Fade fade = M2EdgeFade::FadeOf(carried, view, i);
        if (!fade.Fades() || !shared->m_effects[i]) {
            continue;
        }
        CShaderEffect* effect = EdgeEffect(shared->m_effects[i], fade);
        (effect != shared->m_effects[i] ? faded : stock)++;
        shared->m_effects[i] = effect;
    }
    if (stock) {
        Blizzard::Log::Printf(1, LOG_FILE, "edge fade: %s: %u of %u edge-fade batches drawn without the fade\n", shared->m_fileName, stock, stock + faded);
    }
}

bool Fades(const CShaderEffect* effect) {
    return effect && s_fades.count(effect);
}

bool SameFade(const CShaderEffect* a, const CShaderEffect* b) {
    return a == b || (!Fades(a) && !Fades(b));
}

void SetRows(const CM2SceneRender* render) {
    if (s_fades.empty() || !render->m_curElement || !render->m_curMaterial) {
        return;
    }
    const auto found = s_fades.find(render->m_curElement->m_effect);
    if (found == s_fades.end()) {
        return;
    }
    const uint32_t gxBlend = s_blendModes[render->m_pass][render->m_curMaterial->m_blendMode];
    const M2EdgeFadeRule::Rows rows = M2EdgeFadeRule::RowsOf(found->second, gxBlend, s_mode);
    GxShaderConstantsSet(GxSh_Vertex, M2EdgeFadeRule::FADE_REGISTER, rows.fade, 1);
    GxShaderConstantsSet(GxSh_Vertex, M2EdgeFadeRule::SHARE_REGISTER, rows.share, 1);
}

void SetMode(int32_t mode) {
    s_mode = M2EdgeFadeRule::Clamped(mode);
}

}
