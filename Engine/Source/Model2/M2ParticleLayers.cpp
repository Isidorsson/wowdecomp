// SPDX-License-Identifier: GPL-3.0-or-later
// Particles of several textures (M2ParticleLayers.h): which emitters have them, the built-in programs and their effect.

#include "Engine/Source/Model2/M2ParticleLayers.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Gx/CGxDevice/CGxShader.h"
#include "Engine/Source/Gx/GxBuiltInShaders.h"
#include "Engine/Source/Model2/M2Data.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/Services/ParticleSystem2.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"
#include "Engine/Source/ShaderEffect/ShaderEffectManager.h"
#include <unordered_set>

namespace M2ParticleLayers {

namespace {

constexpr const char* LOG_FILE = "Logs/M2Particles.log";
constexpr const char* PIXEL_PROGRAM = "M2ParticleLayers";
constexpr const char* PIXEL_FILE = "Shaders\\Pixel\\ps_3_0\\M2ParticleLayers.bls";
constexpr uint32_t LIGHT_COUNTS = 5;     // the vertex permutation's local lights, 0 to 4
constexpr uint32_t ALPHA_TEST_FROM = 8;  // the pixel permutations from 8 on test the alpha

#if defined(M2_PARTICLE_LAYER_PROGRAMS)
using BYTE = unsigned char;
#include "kParticleLayersUnlit.h"
#include "kParticleLayersLit0.h"
#include "kParticleLayersLit1.h"
#include "kParticleLayersLit2.h"
#include "kParticleLayersLit3.h"
#include "kParticleLayersLit4.h"
#include "kRibbonLayers.h"
#include "kParticleLayersPixel.h"
#include "kParticleLayersPixelAlphaTest.h"

template <size_t N>
GxShaderCode Code(const BYTE (&bytes)[N]) {
    return { bytes, static_cast<uint32_t>(N) };
}

// The client's vertex permutation: lit + 2 * (local lights + 5 * (influences + 3 * shadow)).
GxShaderCode VertexCode(uint32_t permutation) {
    if (!(permutation & 1)) {
        return Code(kParticleLayersUnlit);
    }
    switch ((permutation / 2) % LIGHT_COUNTS) {
        case 1:
            return Code(kParticleLayersLit1);
        case 2:
            return Code(kParticleLayersLit2);
        case 3:
            return Code(kParticleLayersLit3);
        case 4:
            return Code(kParticleLayersLit4);
        default:
            return Code(kParticleLayersLit0);
    }
}

// A ribbon's: every permutation its one unlit program (ribbons draw with the client's Particle_Unlit).
GxShaderCode RibbonVertexCode(uint32_t) {
    return Code(kRibbonLayers);
}

// The client's pixel permutation: shadow + 4 PCF + 8 alpha test.
GxShaderCode PixelCode(uint32_t permutation) {
    return permutation >= ALPHA_TEST_FROM ? Code(kParticleLayersPixelAlphaTest) : Code(kParticleLayersPixel);
}

constexpr bool HAS_PROGRAMS = true;
#else
GxShaderCode VertexCode(uint32_t) {
    return {};
}

GxShaderCode RibbonVertexCode(uint32_t) {
    return {};
}

constexpr bool HAS_PROGRAMS = false;
#endif

enum class State { Untried, Made, Refused };

// An effect of ours: its vertex program (by name and file) with the shared pixel program.
struct Program {
    const char* name;
    const char* vertexFile;
    GxShaderCodeFor vertexCode;
    State state = State::Untried;
    CShaderEffect* effect = nullptr;
};

Program s_particles = { "M2ParticleLayers", "Shaders\\Vertex\\vs_3_0\\M2ParticleLayers.bls", VertexCode };
Program s_ribbons = { "M2RibbonLayers", "Shaders\\Vertex\\vs_3_0\\M2RibbonLayers.bls", RibbonVertexCode };
bool s_on = true;
std::unordered_set<const CM2Shared*> s_told;
std::unordered_set<const CM2Shared*> s_toldRibbons;

// The model's emitter's index among its own, or count when it is a child emitter (its record is another model's).
uint32_t EmitterIndex(const CM2Model* model, const CParticleEmitter2* emitter, uint32_t count) {
    uint32_t i = 0;
    while (i < count && model->m_particleEmitters[i] != emitter) {
        i++;
    }
    return i;
}

void TellOnce(const CM2Shared* shared, uint32_t index, const ParticleLayers::Layers& layers) {
    if (!s_told.insert(shared).second) {
        return;
    }
    Blizzard::Log::Printf(1, LOG_FILE,
        "particle layers: %s: emitter %u draws textures %u and %u too (colour x%.0f, alpha x%.0f%s, scales %.3f %.3f, drifts (%.3f, %.3f) "
        "(%.3f, %.3f) a second)\n",
        shared->m_fileName, index, layers.textures[0], layers.textures[1], layers.combine[0], layers.combine[1],
        layers.combine[2] ? ", the third colouring" : "", layers.scale[0], layers.scale[1], layers.drift[0][0], layers.drift[0][1],
        layers.drift[1][0], layers.drift[1][1]);
}

bool Loaded(CGxShader* const* shaders, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        if (!shaders[i] || !shaders[i]->m_code.Count()) {
            return false;
        }
    }
    return true;
}

CShaderEffect* Make(const Program& program) {
    if (!HAS_PROGRAMS) {
        Blizzard::Log::Printf(1, LOG_FILE, "%s: the client was built without fxc: no programs\n", program.name);
        return nullptr;
    }
    if (!CShaderEffect::s_enableShaders) {
        Blizzard::Log::Printf(1, LOG_FILE, "%s: shaders are off\n", program.name);
        return nullptr;
    }
#if defined(M2_PARTICLE_LAYER_PROGRAMS)
    GxRegisterBuiltInShader(program.vertexFile, program.vertexCode);
    GxRegisterBuiltInShader(PIXEL_FILE, PixelCode);
#endif
    CShaderEffect* effect = CShaderEffectManager::GetEffect(program.name);
    if (!effect) {
        effect = CShaderEffectManager::CreateEffect(program.name);
        effect->InitEffect(program.name, PIXEL_PROGRAM);
        // The fixed-function pass of the client's Particle effect: Mod, Mod.
        EGxTexOp colorOp = GxTexOp_Mod;
        EGxTexOp alphaOp = GxTexOp_Mod;
        effect->InitFixedFuncPass(&colorOp, &alphaOp, 1);
    }

    constexpr uint32_t vertexCount = sizeof(effect->m_vertexShaders) / sizeof(effect->m_vertexShaders[0]);
    constexpr uint32_t pixelCount = sizeof(effect->m_pixelShaders) / sizeof(effect->m_pixelShaders[0]);
    if (!Loaded(effect->m_vertexShaders, vertexCount) || !Loaded(effect->m_pixelShaders, pixelCount)) {
        Blizzard::Log::Printf(1, LOG_FILE, "%s: the device loads no vs_3_0 and ps_3_0 programs of ours\n", program.name);
        return nullptr;
    }
    Blizzard::Log::Printf(1, LOG_FILE, "%s: effect made (%u vertex and %u pixel permutations)\n", program.name, vertexCount, pixelCount);
    return effect;
}

CShaderEffect* EffectOf(Program& program) {
    if (program.state == State::Untried) {
        program.effect = Make(program);
        program.state = program.effect ? State::Made : State::Refused;
    }
    return program.effect;
}

// The model's own texture of the index, or null.
CTexture* ModelTexture(const CM2Model* model, const M2Data* data, uint16_t index) {
    return index < data->m_textures.m_count ? model->m_textures[index] : nullptr;
}

}

CShaderEffect* Effect() {
    return EffectOf(s_particles);
}

CShaderEffect* RibbonEffect() {
    return EffectOf(s_ribbons);
}

bool Find(const CM2Model* model, const CParticleEmitter2* emitter, ParticleLayers::Layers& layers,
    CTexture* (&textures)[ParticleLayers::LAYERS]) {
    if (!s_on || !model || !emitter || emitter->m_params.m_particleType || !model->m_shared || !model->m_particleEmitters ||
        !model->m_textures || !model->m_shared->m_data) {
        return false;
    }

    const CM2Shared* shared = model->m_shared;
    const M2Data* data = shared->m_data;
    uint32_t count = data->m_particles.m_count;
    uint32_t index = EmitterIndex(model, emitter, count);
    if (index == count) {
        return false;
    }

    const uint8_t* after = reinterpret_cast<const uint8_t*>(data->m_particles.Data() + count);
    const uint8_t* records = ParticleLayers::FindRecords(after, reinterpret_cast<const uint8_t*>(data) + shared->m_fileSize, count);
    if (!records || !ParticleLayers::Decode(records + index * ParticleLayers::RECORD_SIZE, layers)) {
        return false;
    }

    for (uint32_t k = 0; k < ParticleLayers::LAYERS; k++) {
        if (!(textures[k] = ModelTexture(model, data, layers.textures[k]))) {
            return false;
        }
    }
    TellOnce(shared, index, layers);
    return true;
}

bool FindRibbon(const CM2Model* model, uint32_t index, CTexture* (&textures)[ParticleLayers::LAYERS]) {
    if (!s_on || !model || !model->m_shared || !model->m_textures || !model->m_shared->m_data) {
        return false;
    }

    const CM2Shared* shared = model->m_shared;
    const M2Data* data = shared->m_data;
    uint32_t count = data->m_ribbons.m_count;
    if (index >= count || !data->m_ribbons[index].m_materialIndices.m_count) {
        return false;
    }

    const uint8_t* after = reinterpret_cast<const uint8_t*>(data->m_ribbons.Data() + count);
    const uint8_t* records = ParticleLayers::FindRibbonRecords(after, reinterpret_cast<const uint8_t*>(data) + shared->m_fileSize, count);
    uint16_t ids[ParticleLayers::LAYERS];
    uint32_t kept = data->m_ribbons[index].m_textureIndices.m_count;
    if (!records || !ParticleLayers::DecodeRibbon(records + index * ParticleLayers::RIBBON_RECORD_SIZE, kept, ids)) {
        return false;
    }

    for (uint32_t k = 0; k < ParticleLayers::LAYERS; k++) {
        if (!(textures[k] = ModelTexture(model, data, ids[k]))) {
            return false;
        }
    }

    if (s_toldRibbons.insert(shared).second) {
        Blizzard::Log::Printf(1, LOG_FILE, "ribbon layers: %s: ribbon %u draws textures %u and %u too, in one pass\n", shared->m_fileName, index,
            ids[0], ids[1]);
    }
    return true;
}

void SetOn(bool on) {
    s_on = on;
}

}
