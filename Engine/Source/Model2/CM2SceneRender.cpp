#include <cmath>
#include <cstdint>
#include "Engine/Source/Model2/CM2SceneRender.h"
#include "Engine/Source/Gx/CGxBuf.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Model2/M2Cache.h"
#include "Engine/Source/Model2/M2Light.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/Services/ParticleSystem2.h"
#include "Engine/Source/Services/RibbonEmitter.h"
#include "Engine/Source/Services/Texture.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"
#include "Engine/Source/ShaderEffect/ShaderEffectManager.h"
#include "Engine/Source/ShaderEffect/ShadowCache.h"
#include "Engine/Source/Storm/H/storm.h"
#include "Engine/Source/Tempest/C4Vector.h"
#include "Engine/Source/Tempest/CMath.h"
#include "WarcraftXL/Profile.h"
#include "Engine/Source/Tempest/CImVector.h"
#include "WarcraftXL/Seams.h"
#include "Engine/Source/Model2/M2ParticleLayers.h"
#include "Engine/Source/Model2/M2DepthFade.h"
#include "Engine/Source/Model2/M2EdgeFadeDraw.h"
#include "Engine/Source/Model2/M2GroundConform.h"
#include "Engine/Source/Model2/M2RibbonCurve.h"
#include "Engine/Source/Model2/M2TextureStages.h"
#include "Engine/Source/Services/ParticleFade.h"

// STATIC: 0x00A45390
const CM2SceneRender::FOG_MODE s_fogModes[M2BLEND_COUNT] = { CM2SceneRender::FOG_LIGHTING_COLOR, CM2SceneRender::FOG_LIGHTING_COLOR, CM2SceneRender::FOG_LIGHTING_COLOR, CM2SceneRender::FOG_BLACK, CM2SceneRender::FOG_BLACK, CM2SceneRender::FOG_WHITE, CM2SceneRender::FOG_GRAY, CM2SceneRender::FOG_BLACK };

// STATIC: 0x00AF58A8
static C44Matrix s_identity;

// Not in the original: the bones a draw hands the bone palette (GxBonePaletteSet).
static C34Matrix s_paletteBones[256];

// Not in the original: after a particle draw's SetupMaterial, a fading model's blend-add particles (ParticleFade.h).
static void SetupParticleFade(const CParticleEmitter2* emitter) {
    const ParticleFade::State state = ParticleFade::StateFor(emitter->m_params.m_material.m_blendMode, emitter->m_alphaScale, g_theGxDevicePtr->Caps().m_blendFactor != 0);
    if (state.blend == GxBlend_BlendAddFaded) {
        g_theGxDevicePtr->RsSet(GxRs_BlendFactor, state.factor);
        GxRsSet(GxRs_BlendingMode, static_cast<int32_t>(state.blend));
    }
}

#if defined(WOWDECOMP_ARCH_64)
// WraithEngine B1.1: the direct piece builder's check (at the end of this file).
namespace M2Direct {
    void Before(const CM2SceneRender* r);
    void After(const CM2SceneRender* r);
}
// WraithEngine "repeated pieces" (at the end of this file).
namespace M2Repeat {
    void     SetList(M2PASS pass, M2Element* elements, uint32_t* indices, uint32_t at, uint32_t count);
    uint32_t Prepare(CM2SceneRender* r);
    void     Finish(CM2SceneRender* r, uint32_t prepared);
    uint32_t Consumed();
}
#endif

#if defined(WOWDECOMP_ARCH_64)
// Particle preparation on several threads (x64 only, not in the original).
// The original works out every particle's corners (smoke, bubbles, fire, sparks) on the main thread,
// one emitter after another, while drawing. Here, before a pass draws, the corners of every particle
// emitter in it are worked out side by side on worker threads into a scratch buffer; the draw then only
// copies them. Emitters that sort their particles, or have model particles, keep the original path.
// WXL_PARTICLE_THREADS=1 (or WXL_WORKERS=1) turns it off; a number sets how many threads (main thread included) share it.
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include "Engine/Source/Model2/M2WorkPool.h"
#include <vector>

#define WXL_PARTICLE_PREP 1

static uint32_t CountParticleBatch(uint32_t index, M2Element* elements, uint32_t* indices, uint32_t count, uint32_t* outVertices, uint32_t* outIndexCount);

namespace ParticlePrep {
    struct Job {
        CParticleEmitter2* emitter;
        const C44Matrix*   frame;
        size_t             offset;
    };

    std::vector<Job>                                  s_jobs;
    std::vector<uint8_t>                              s_arena;
    std::unordered_map<CParticleEmitter2*, size_t>    s_found; // emitter -> its job
    C44Matrix                                         s_view;
    int                                               s_depth = 0;
    // Stage 8 (off by default): the pass's jobs run on the helpers while the main thread draws on;
    // a draw that reaches a prepared emitter waits for its job only. WXL_PARTICLE_OVERLAP=1 turns it
    // on. Measured in Orgrimmar at particle density 1.0: the preparation left the main thread
    // (0.42 -> <0.1 ms) but came back as waiting at the pass's first particles; no fps gain.
    std::unique_ptr<std::atomic<uint8_t>[]>           s_ready;
    size_t                                            s_readyCap = 0;
    bool                                              s_kicked = false;
    inline int Threads() {
        return M2WorkPool::Threads();
    }

    inline bool Overlap() {
        static const bool on = [] {
            const char* text = getenv("WXL_PARTICLE_OVERLAP");
            return text && text[0] == '1';
        }();
        return on;
    }

    inline void RunJob(uint32_t index, void*) {
        const Job& job = s_jobs[index];
        job.emitter->PrepareVertices(job.frame, s_view, s_arena.data() + job.offset);
        s_ready[index].store(1, std::memory_order_release);
    }

    // The prepared corners of an emitter in this pass, or nullptr if it was not prepared.
    inline const uint8_t* Find(CParticleEmitter2* emitter) {
        if (s_depth != 1 || s_found.empty()) {
            return nullptr;
        }
        auto it = s_found.find(emitter);
        if (it == s_found.end()) {
            return nullptr;
        }
        const size_t job = it->second;
        if (s_kicked && !s_ready[job].load(std::memory_order_acquire)) {
#if WXL_FRAME_ENABLED
            const double t0 = wxl::frame::NowMs();
#endif
            while (!s_ready[job].load(std::memory_order_acquire)) {
                _mm_pause();
            }
#if WXL_FRAME_ENABLED
            wxl::frame::Count("particles: main thread waited for helpers ms", wxl::frame::NowMs() - t0);
#endif
        }
        return s_arena.data() + s_jobs[job].offset;
    }

    // The overlapped batch, if one is out, is finished (the main thread helps with what is left).
    inline void Settle() {
        if (s_kicked) {
            M2WorkPool::Get()->Join();
            s_kicked = false;
        }
    }

    // Only the outermost model pass prepares (a callback may draw another scene inside it).
    struct DrawScope {
        bool outermost;
        DrawScope() : outermost(++s_depth == 1) {
            if (outermost) {
                Settle();
                s_found.clear();
            }
        }
        ~DrawScope() {
            if (outermost) {
                Settle();
                s_found.clear();
            }
            s_depth--;
        }
    };
}

// Works out, on several threads, the corners of every plain particle emitter this pass will draw,
// grouping them exactly as the draw loop below will.
void CM2SceneRender::PrepareParticles(M2Element* elements, uint32_t* indices, uint32_t count) {
    using namespace ParticlePrep;
    if (Threads() == 0) {
        return;
    }
    WXL_CORE_ZONE("M2.ParticlePrep");

    s_jobs.clear();
    size_t total = 0;

    for (uint32_t i = 0; i < count; i++) {
        M2Element* element = &elements[indices[i]];

        if (element->m_type != M2_ELEMENT_DOODAD_BATCH && (element->m_model->m_runtimeFlags & M2_FLAGS::M2_CULLED) && element->m_type != M2_ELEMENT_PARTICLE) {
            continue;
        }

        if (element->m_type == M2_ELEMENT_DOODAD_BATCH) {
            i += element->m_count - 1;
            continue;
        }

        if (element->m_type != M2_ELEMENT_PARTICLE) {
            continue;
        }

        uint32_t vertices = 0;
        uint32_t indexCount = 0;
        const uint32_t batched = CountParticleBatch(i, elements, indices, count, &vertices, &indexCount);

        if (!vertices || !indexCount) {
            continue; // the draw loop handles it on its own, as before
        }

        // The draw uses the first emitter's model for the whole batch.
        const C44Matrix* frame = element->m_model->m_frameOfReference;

        for (uint32_t k = 0; k < batched; k++) {
            CParticleEmitter2* emitter = elements[indices[i + k]].m_emitter;
            if (!emitter->CanPrepareVertices() || !TextureGetGxTex(emitter->m_texture, 0, nullptr)) {
                continue;
            }
            if (s_found.count(emitter)) {
                continue;
            }
            // An emitter of several textures builds its own vertices when it is drawn (DrawLayeredParticle).
            ParticleLayers::Layers layers;
            CTexture* textures[ParticleLayers::LAYERS];
            if (M2ParticleLayers::Find(elements[indices[i + k]].m_model, emitter, layers, textures)) {
                continue;
            }
            s_found[emitter] = s_jobs.size();
            s_jobs.push_back(Job{ emitter, frame, total });
            total += (emitter->PreparedVertexBytes() + 15) & ~static_cast<size_t>(15);
        }

        i += batched - 1;
    }

    if (s_jobs.empty()) {
        return;
    }

    if (s_arena.size() < total) {
        s_arena.resize(total + total / 2);
    }

    // The view the draw sets for particles (SetupBillboardView), worked out without touching the device.
    s_view = this->m_scene->m_view;
    s_view.Translate(*reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0));

    if (s_readyCap < s_jobs.size()) {
        s_readyCap = s_jobs.size() * 2;
        s_ready.reset(new std::atomic<uint8_t>[s_readyCap]);
    }
    for (size_t k = 0; k < s_jobs.size(); k++) {
        s_ready[k].store(0, std::memory_order_relaxed);
    }

    M2WorkPool::Pool* pool = M2WorkPool::Get();
    if (pool && s_jobs.size() >= 4 && Overlap() && pool->Kick(static_cast<uint32_t>(s_jobs.size()), &RunJob, nullptr)) {
        s_kicked = true; // the helpers prepare while the draw goes on; Find waits per emitter
#if WXL_FRAME_ENABLED
        wxl::frame::Count("particles: passes prepared in the background", 1.0);
#endif
    } else if (pool && s_jobs.size() >= 4) {
        pool->Run(static_cast<uint32_t>(s_jobs.size()), &RunJob, nullptr);
    } else {
        for (uint32_t k = 0; k < s_jobs.size(); k++) {
            RunJob(k, nullptr);
        }
    }
}
#else
#define WXL_PARTICLE_PREP 0
#endif

// VERIFY: 6a3520ef manual
// OFFSET: 0x0081F330
CM2SceneRender::CM2SceneRender(CM2Scene* scene) {
    this->m_scene = scene;
    this->m_cache = scene->m_cache;
    this->m_prevElement = nullptr;
    this->m_curElement = nullptr;
    this->m_prevType = M2_ELEMENT_UNSET;
    this->m_curType = M2_ELEMENT_UNSET;
    this->m_prevModel = nullptr;
    this->m_curModel = nullptr;
    this->m_prevShared = nullptr;
    this->m_curShared = nullptr;
    this->m_data = nullptr;
    this->m_prevLighting = nullptr;
    this->m_curLighting = nullptr;
    this->m_prevLocalLighting = 0;
    this->m_curLocalLighting = 0;
    this->m_prevFogMode = FOG_UNSET;
    this->m_curFogMode = FOG_UNSET;
    this->m_prevBatch = nullptr;
    this->m_curBatch = nullptr;
    this->m_prevSkinSection = nullptr;
    this->m_curSkinSection = nullptr;
    this->m_prevMaterial = nullptr;
    this->m_curMaterial = nullptr;
    this->m_defaultMaterial.m_flags = M2Material::FLAGS::NONE;
    this->m_defaultMaterial.m_blendMode = M2BLEND_OPAQUE;
    this->m_particleEffect = CShaderEffectManager::GetEffect("Particle");
    this->m_particleUnlitEffect = CShaderEffectManager::GetEffect("Particle_Unlit");
    this->m_projectedModModEffect = CShaderEffectManager::GetEffect("Projected_ModMod");
    this->m_projectedModModUnlitEffect = CShaderEffectManager::GetEffect("Projected_ModMod_Unlit");
    this->m_projectedModAddEffect = CShaderEffectManager::GetEffect("Projected_ModAdd");
    this->m_projectedModAddUnlitEffect = CShaderEffectManager::GetEffect("Projected_ModAdd_Unlit");
}

// VERIFY: 43a75437 manual
// OFFSET: 0x0081F450
void CM2SceneRender::SetupTextures() {
    if (this->m_curType > M2_ELEMENT_DOODAD_BATCH) {
        for (uint32_t i = 0; i < 2; i++) {
            g_theGxDevicePtr->RsSet(static_cast<EGxRenderState>(GxRs_Texture0 + i), nullptr);
            CShaderEffect::SetTexMtx_Identity(i);
        }

        return;
    }

    M2Batch* batch = this->m_curBatch;
    // Not in the original: a batch of three textures or more sets its first two stages only (M2TextureStages.h).
    uint32_t count = M2TextureStages::Bound(batch->m_textureCount, CShaderEffect::s_enableShaders != 0);
    int32_t envSecond;

    if (!CShaderEffect::s_enableShaders) {
        if (batch->m_shader & M2Batch::SHADER_ID::SPECIAL) {
            count = 1;
        }

        envSecond = 0;
    } else {
        envSecond = (batch->m_shader & M2Batch::SHADER_ID::TEX_COORD_1) && count == 1;
    }

    uint32_t i = 0;

    if (count) {
        uint32_t shift = 4;

        do {
            uint32_t combo = this->m_data->m_textureCombos[i + this->m_curBatch->m_textureComboIndex];
            CGxTex* gxTex = nullptr;
            CTexture* texture;

            if (combo < this->m_data->m_textures.m_count && (texture = this->m_curModel->m_textures[combo]) != nullptr) {
                gxTex = TextureGetGxTex(texture, 1, nullptr);

                if (gxTex) {
                    uint32_t flags = this->m_data->m_textures[combo].m_flags;
                    GxTexSetWrap(gxTex, static_cast<EGxTexWrapMode>(flags & 1), static_cast<EGxTexWrapMode>((flags >> 1) & 1));
                }
            }

            g_theGxDevicePtr->RsSet(static_cast<EGxRenderState>(GxRs_Texture0 + i), gxTex);

            uint32_t transform = this->m_data->m_textureTransformCombos[i + this->m_curBatch->m_textureTransformComboIndex];
            uint32_t stage = envSecond ? 1 : i;
            uint16_t shader = this->m_curBatch->m_shader;

            if ((shader & M2Batch::SHADER_ID::SPECIAL) || !((shader >> shift) & M2COMBINER_ENVMAP)) {
                if (transform >= this->m_data->m_textureTransforms.m_count) {
                    CShaderEffect::SetTexMtx_Identity(stage);
                } else {
                    CShaderEffect::SetTexMtx(this->m_curModel->m_textureMatrices[transform], stage);
                }
            } else {
                CShaderEffect::SetTexMtx_SphereMap(stage);
            }

            shift -= 4;
            i++;
        } while (i < count);

        if (i >= 2) {
            return;
        }
    }

    do {
        g_theGxDevicePtr->RsSet(static_cast<EGxRenderState>(GxRs_Texture0 + i), nullptr);
        i++;
    } while (i < 2);
}

// VERIFY: 64c8b0c5 manual
// OFFSET: 0x0081F620
void CM2SceneRender::SetupBillboardView(const C3Vector& position) {
    C44Matrix view = this->m_scene->m_view;
    view.Translate(position);
    g_theGxDevicePtr->XformSetView(view);

    CGxMatrixStack& world = g_theGxDevicePtr->m_xforms[GxXform_World];
    world.m_dirty = 1;
    world.m_flags[world.m_level] &= ~CGxMatrixStack::F_Identity;
    world.m_mtx[world.m_level] = s_identity;
}

// VERIFY: 83b1c9c6 manual
// OFFSET: 0x0081F6A0
void CM2SceneRender::EndFixed() {
    g_theGxDevicePtr->RsPop();
    g_theGxDevicePtr->XformSetView(s_identity);

    CGxMatrixStack& world = g_theGxDevicePtr->m_xforms[GxXform_World];
    world.m_dirty = 1;
    world.m_flags[world.m_level] &= ~CGxMatrixStack::F_Identity;
    world.m_mtx[world.m_level] = s_identity;
}

// VERIFY: fc4925ef auto
// OFFSET: 0x0081F700
void CM2SceneRender::SetBatchVertices(int32_t sharedVertices) {
    if (CShaderEffect::s_enableShaders) {
        if (this->m_curType != this->m_prevType || this->m_curShared != this->m_prevShared) {
            this->m_curShared->SetVertices(0);
        }

        return;
    }

    uint32_t env = this->m_curBatch->m_shader & M2Batch::SHADER_ID::TEX_COORD_1;
    int32_t sameEnv = this->m_prevBatch && env == (this->m_prevBatch->m_shader & M2Batch::SHADER_ID::TEX_COORD_1);

    if (sharedVertices) {
        if (this->m_curType != this->m_prevType || this->m_curShared != this->m_prevShared || !sameEnv) {
            this->m_curShared->SetVertices(env != 0);
        }
    } else if (this->m_curType != this->m_prevType || this->m_curModel != this->m_prevModel || this->m_curSkinSection != this->m_prevSkinSection || !sameEnv) {
        if (this->m_curBatch->m_flags & M2Batch::FLAGS::MULTI_SAMPLE_VERTICES) {
            this->m_curModel->SetVerticesMultiSample(this->m_curElement->m_flags & M2Element::FLAGS::OPTIMIZED, this->m_curSkinSection);
        } else {
            this->m_curModel->SetVertices(this->m_curElement->m_flags & M2Element::FLAGS::OPTIMIZED, this->m_curSkinSection, env != 0);
        }
    }
}

// VERIFY: 8bd7c1b0 auto
// OFFSET: 0x0081F800
int32_t CM2SceneRender::LightingColorsMatch(const CM2Lighting* a, const CM2Lighting* b) {
    return fabsf(a->m_sunAmbient.x - b->m_sunAmbient.x) < 0.0039215689f && fabsf(a->m_sunAmbient.y - b->m_sunAmbient.y) < 0.0039215689f && fabsf(a->m_sunAmbient.z - b->m_sunAmbient.z) < 0.0039215689f && fabsf(a->m_sunDiffuse.x - b->m_sunDiffuse.x) < 0.0039215689f && fequalz(a->m_sunDiffuse.y, b->m_sunDiffuse.y, 0.0039215689f) && fequalz(a->m_sunDiffuse.z, b->m_sunDiffuse.z, 0.0039215689f);
}

// VERIFY: 702a8f8e manual
// OFFSET: 0x0081FB10
void CM2SceneRender::SetupLighting() {
    M2Material* material = this->m_curMaterial;
    BOOL localLighting = !(material->m_flags & M2Material::FLAGS::UNLIT) && s_localLighting[material->m_blendMode];
    uint32_t shadow = this->m_curElement->m_shadowValue;

    this->m_curLocalLighting = localLighting;
    CShaderEffect::SetLocalLighting(this->m_curLighting, localLighting, nullptr);
    CShaderEffect::s_shadowValue = shadow;

    FOG_MODE fogMode;

    if ((this->m_curMaterial->m_flags & M2Material::FLAGS::UNFOGGED) || this->m_curLighting->m_fogScale <= 0.0f) {
        fogMode = FOG_DISABLED;
    } else {
        fogMode = s_fogModes[this->m_curMaterial->m_blendMode];
    }

    this->m_curFogMode = fogMode;

    if (fogMode) {
        uint32_t color = 0;

        switch (fogMode) {
            case FOG_LIGHTING_COLOR: {
                const C3Vector& fogColor = this->m_curLighting->m_fogColor;
                uint8_t b = fogColor.z > 0.0f ? static_cast<uint8_t>(fogColor.z < 1.0f ? fogColor.z * 255.0f + 0.5f : 255.0f) : 0;
                uint8_t g = fogColor.y > 0.0f ? static_cast<uint8_t>(1.0f > fogColor.y ? fogColor.y * 255.0f + 0.5f : 255.0f) : 0;
                uint8_t r = 0.0f < fogColor.x ? static_cast<uint8_t>(1.0f > fogColor.x ? 255.0f * fogColor.x + 0.5f : 255.0f) : 0;
                color = 0xFF000000 | (r << 16) | (g << 8) | b;
                break;
            }
            case FOG_BLACK:
                color = 0;
                break;
            case FOG_WHITE:
                color = 0xFFFFFF;
                break;
            case FOG_GRAY:
                color = 0x808080;
                break;
            default:
                break;
        }

        CShaderEffect::SetFogParams(this->m_curLighting->m_fogStart, this->m_curLighting->m_fogEnd, this->m_curLighting->m_fogDensity, *reinterpret_cast<CImVector*>(&color));
        CShaderEffect::SetFogEnabled(1);
    } else {
        CShaderEffect::SetFogEnabled(0);
    }

    if (this->m_curType == this->m_prevType && this->m_curModel == this->m_prevModel && this->m_curLighting == this->m_prevLighting && !((this->m_curElement->m_flags ^ this->m_prevElement->m_flags) & M2Element::FLAGS::LIQUID_CLIP)) {
        return;
    }

    if (this->m_curElement->m_flags & M2Element::FLAGS::LIQUID_CLIP) {
        C4Vector plane;
        plane.x = this->m_curLighting->m_liquidPlane.n.x;
        plane.y = this->m_curLighting->m_liquidPlane.n.y;
        plane.z = this->m_curLighting->m_liquidPlane.n.z;
        plane.w = this->m_curLighting->m_liquidPlane.d;

        if (g_theGxDevicePtr->DeviceApi() && CShaderEffect::s_enableShaders) {
            plane = plane * this->m_matrix;
        }

        if (this->m_pass == M2PASS_2) {
            plane.x = -plane.x;
            plane.y = -plane.y;
            plane.z = -plane.z;
            plane.w = -plane.w;
        }

        g_theGxDevicePtr->ClipPlaneSet(0, *reinterpret_cast<C4Plane*>(&plane));
        GxRsSet(GxRs_ClipPlaneMask, 1);
    } else {
        GxRsSet(GxRs_ClipPlaneMask, 0);
    }
}

// VERIFY: 767b92a0 manual
// OFFSET: 0x0081FE90
void CM2SceneRender::SetupMaterial() {
    if (this->m_curType != this->m_prevType || this->m_curMaterial != this->m_prevMaterial || ((this->m_prevElement->m_flags ^ this->m_curElement->m_flags) & M2Element::FLAGS::DEPTH_ONLY) || this->m_prevElement->m_alpha != this->m_curElement->m_alpha) {
        int32_t blend;

        if (this->m_curElement->m_flags & M2Element::FLAGS::DEPTH_ONLY) {
            blend = this->m_curMaterial->m_blendMode == M2BLEND_ALPHA_KEY;
        } else {
            blend = s_blendModes[this->m_pass][this->m_curMaterial->m_blendMode];
        }

        GxRsSet(GxRs_ColorWrite, (this->m_curElement->m_flags & M2Element::FLAGS::DEPTH_ONLY) ? 0 : 15);
        GxRsSet(GxRs_BlendingMode, blend);

        float alphaRef;

        // WarcraftXL: blend add (7) adds colour where alpha is 0 too, so nothing may be alpha-tested away
        if (this->m_curMaterial->m_blendMode == M2BLEND_OPAQUE || this->m_curMaterial->m_blendMode == M2BLEND_BLEND_ADD) {
            alphaRef = 0.0f;
        } else if (this->m_curMaterial->m_blendMode == M2BLEND_ALPHA_KEY) {
            alphaRef = this->m_curElement->m_alpha * 0.87843138f;
        } else {
            alphaRef = 0.0039215689f;
        }

        CShaderEffect::SetAlphaRef(alphaRef);
    }

    if (this->m_curType != this->m_prevType || this->m_curMaterial != this->m_prevMaterial) {
        GxRsSet(GxRs_Culling, !(this->m_curMaterial->m_flags & M2Material::FLAGS::TWO_SIDED));
        GxRsSet(GxRs_DepthTest, !(this->m_curMaterial->m_flags & M2Material::FLAGS::NO_DEPTH_TEST));
        GxRsSet(GxRs_DepthWrite, !(this->m_curMaterial->m_flags & M2Material::FLAGS::NO_DEPTH_WRITE));
    }

    float scale = 1.0f;

    if (!CShaderEffect::s_enableShaders && this->m_curType != M2_ELEMENT_DOODAD_BATCH) {
        int32_t normalize;

        if (this->m_curType > M2_ELEMENT_DOODAD_BATCH) {
            const C44Matrix& matrix = this->m_curModel->m_matrixF4;
            normalize = fabsf(matrix.a2 * matrix.a2 + matrix.a1 * matrix.a1 + matrix.a0 * matrix.a0 - 1.0f) > 0.001f;
            GxRsSet(GxRs_NormalizeNormals, normalize);
        } else if (this->m_curSkinSection->m_boneCount != 1) {
            GxRsSet(GxRs_NormalizeNormals, 1);
        } else {
            const C44Matrix& bone = this->m_curModel->m_boneMatrices[this->m_data->m_boneCombos[this->m_curSkinSection->m_boneComboIndex]];
            normalize = fabsf(bone.a2 * bone.a2 + bone.a1 * bone.a1 + bone.a0 * bone.a0 - 1.0f) > 0.001f;
            GxRsSet(GxRs_NormalizeNormals, normalize);
        }

        scale = 1.0f;
    }

    M2Element* element = this->m_curElement;

    if (element->m_type > M2_ELEMENT_DOODAD_BATCH) {
        if (this->m_curType != this->m_prevType || this->m_prevElement->m_alpha != element->m_alpha) {
            C4Vector diffuse;
            diffuse.x = scale;
            diffuse.y = scale;
            diffuse.z = scale;
            diffuse.w = element->m_alpha;
            CShaderEffect::SetDiffuse(diffuse);

            C4Vector emissive;
            emissive.x = 0.0f;
            emissive.y = 0.0f;
            emissive.z = 0.0f;
            emissive.w = 0.0f;
            CShaderEffect::SetEmissive(emissive);
        }

        return;
    }

    if (this->m_curType == this->m_prevType && this->m_curShared == this->m_prevShared && this->m_curLocalLighting == this->m_prevLocalLighting && this->m_curMaterial->m_blendMode == this->m_prevMaterial->m_blendMode && this->m_prevBatch && this->m_curBatch->m_colorIndex == this->m_prevBatch->m_colorIndex && this->m_prevElement->m_alpha == element->m_alpha) {
        if (!(this->m_curModel->m_diffuseColor != this->m_prevModel->m_diffuseColor) && !(this->m_curModel->m_emissiveColor != this->m_prevModel->m_emissiveColor)) {
            return;
        }

        scale = 1.0f;
        element = this->m_curElement;
    }

    C3Vector diffuse = this->m_curModel->m_diffuseColor;
    C3Vector emissive = this->m_curModel->m_emissiveColor;
    M2BLEND blend = this->m_curMaterial->m_blendMode;

    if (blend == M2BLEND_MOD || blend == M2BLEND_MOD2X) {
        if (blend == M2BLEND_MOD2X) {
            scale = 0.5f;
        }

        diffuse.x = 0.0f;
        diffuse.y = 0.0f;
        diffuse.z = 0.0f;
        emissive.x = scale;
        emissive.y = scale;
        emissive.z = scale;
    } else {
        uint32_t colorIndex = this->m_curBatch->m_colorIndex;

        if (colorIndex < this->m_data->m_colors.m_count) {
            const C3Vector& color = this->m_curModel->m_colors[colorIndex].m_colorTrack.m_currentValue;
            diffuse.x = color.x * diffuse.x;
            diffuse.y = color.y * diffuse.y;
            diffuse.z = color.z * diffuse.z;
        }

        if (!this->m_curLocalLighting) {
            emissive.x = emissive.x + diffuse.x;
            emissive.y = emissive.y + diffuse.y;
            emissive.z = emissive.z + diffuse.z;
            diffuse.x = 0.0f;
            diffuse.y = 0.0f;
            diffuse.z = 0.0f;
        }
    }

    C4Vector color;
    color.x = diffuse.x;
    color.y = diffuse.y;
    color.z = diffuse.z;
    color.w = element->m_alpha;
    CShaderEffect::SetDiffuse(color);

    color.x = emissive.x;
    color.y = emissive.y;
    color.z = emissive.z;
    color.w = 0.0f;
    CShaderEffect::SetEmissive(color);
}

// VERIFY: aeedaf63 manual
// OFFSET: 0x008203B0
void CM2SceneRender::DrawBatch() {
    DebugLog("Batch: model=%s index=%d", this->m_curModel->m_shared->m_fileNameWithoutPath, this->m_curElement->m_index);

    M2Element* element = this->m_curElement;
    this->m_curBatch = element->m_batch;
    this->m_curSkinSection = element->m_skinSection;
    this->m_curMaterial = &this->m_data->m_materials[this->m_curBatch->m_materialIndex];
#if defined(WOWDECOMP_ARCH_64)
    M2Direct::Before(this); // WXL_DIRECT_CHECK=1 only: the builder's result, compared below
#endif
    // Timed parts of one model piece (Logs/FrameStutter.log): setting up, bones, buffers, the draw itself.
    WXL_FRAME_HOT_VAR(setupScope, "Piece.Setup");
    element->m_effect->SetCurrent();

    this->SetupLighting();
    this->SetupMaterial();
    this->SetupTextures();
#if WXL_FRAME_ENABLED
    setupScope.End();
#endif

    {
    WXL_FRAME_HOT("Piece.Bones");
    if (CShaderEffect::s_enableShaders && (this->m_curType != this->m_prevType || this->m_curModel != this->m_prevModel || this->m_curSkinSection->m_boneComboIndex != this->m_prevSkinSection->m_boneComboIndex) && g_theGxDevicePtr->Caps().BonePalette()) {
        // Not in the original: a device with a bone palette takes the bones there, not from c31.
        M2PaletteBones(s_paletteBones, this->m_curModel, this->m_data, this->m_curSkinSection->m_boneComboIndex, this->m_curSkinSection->m_boneCount);
        GxBonePaletteSet(s_paletteBones, this->m_curSkinSection->m_boneCount);
    } else if (CShaderEffect::s_enableShaders && (this->m_curType != this->m_prevType || this->m_curModel != this->m_prevModel || this->m_curSkinSection->m_boneComboIndex != this->m_prevSkinSection->m_boneComboIndex)) {
        float* constants = g_theGxDevicePtr->ShaderConstantsLock(GxSh_Vertex) + 31 * 4;

        for (uint32_t i = 0; i < this->m_curSkinSection->m_boneCount; i++) {
            const C44Matrix& bone = this->m_curModel->m_boneMatrices[this->m_data->m_boneCombos[i + this->m_curSkinSection->m_boneComboIndex]];
            constants[0] = bone.a0;
            constants[1] = bone.b0;
            constants[2] = bone.c0;
            constants[3] = bone.d0;
            constants[4] = bone.a1;
            constants[5] = bone.b1;
            constants[6] = bone.c1;
            constants[7] = bone.d1;
            constants[8] = bone.a2;
            constants[9] = bone.b2;
            constants[10] = bone.c2;
            constants[11] = bone.d2;
            constants += 12;
        }

        g_theGxDevicePtr->ShaderConstantsUnlock(GxSh_Vertex, 31, 3 * this->m_curSkinSection->m_boneCount);
    }
    }

    WXL_FRAME_HOT_VAR(buffersScope, "Piece.Buffers");
    if (this->m_curElement->m_flags & M2Element::FLAGS::OPTIMIZED) {
        if (this->m_curType != this->m_prevType || this->m_curModel != this->m_prevModel) {
            this->m_curModel->SetIndices();
        }
    } else if (this->m_curType != this->m_prevType || this->m_curShared != this->m_prevShared || (this->m_prevElement->m_flags & M2Element::FLAGS::OPTIMIZED)) {
        this->m_curShared->SetIndices();
    }

    int32_t sharedVertices = this->m_curModel->m_shared->m_data->m_bones.m_count == 1 && (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_SINGLE_BONE_SHARED_VERTICES);
    this->SetBatchVertices(sharedVertices);
    CShaderEffect::SetShaders(this->m_curElement->m_vertexPermute, this->m_curElement->m_pixelPermute);
#if WXL_FRAME_ENABLED
    buffersScope.End();
#endif
#if defined(WOWDECOMP_ARCH_64)
    M2Direct::After(this);
#endif
    // Not in the original: the edge fade (M2EdgeFadeDraw.h), after the bones, which may fill the registers up to c255.
    M2EdgeFadeDraw::SetRows(this);
    // Not in the original: a flat spell sheet laid on the ground draws offscreen first (M2GroundConform.h).
    const bool conformed = M2GroundConform::Begin(this);
    // Not in the original: the depth fade (M2DepthFade.h).
    const bool faded = M2DepthFade::Begin(this, conformed);

#if defined(WOWDECOMP_ARCH_64)
    // The same piece of the next models (if any can share this draw) handed over with it. Not with an effect of our
    // own on the draw: its registers and passes belong to this piece alone.
    const uint32_t repeats = conformed || faded || M2EdgeFadeDraw::Fades(this->m_curElement->m_effect) ? 0 : M2Repeat::Prepare(this);
#endif
    WXL_FRAME_HOT("Piece.Draw"); // handing the piece to the renderer
    CGxBatch batch;
    batch.m_primType = GxPrim_Triangles;
    batch.m_start = M2SkinSectionDrawStart(*this->m_curSkinSection);
    batch.m_count = this->m_curSkinSection->m_indexCount;

    if (CShaderEffect::s_enableShaders) {
        GxDrawIndexRange(&batch, this->m_curSkinSection->m_vertexStart, this->m_curSkinSection->m_vertexCount + this->m_curSkinSection->m_vertexStart - 1);
    } else if (sharedVertices) {
        CGxMatrixStack& world = g_theGxDevicePtr->m_xforms[GxXform_World];
        world.m_dirty = 1;
        world.m_flags[world.m_level] &= ~CGxMatrixStack::F_Identity;
        world.m_mtx[world.m_level] = this->m_curModel->m_boneMatrices[0];

        GxDrawIndexRange(&batch, this->m_curSkinSection->m_vertexStart, this->m_curSkinSection->m_vertexCount + this->m_curSkinSection->m_vertexStart - 1);

        CGxMatrixStack& restore = g_theGxDevicePtr->m_xforms[GxXform_World];
        restore.m_dirty = 1;
        restore.m_flags[restore.m_level] &= ~CGxMatrixStack::F_Identity;
        restore.m_mtx[restore.m_level] = s_identity;
    } else {
        GxDrawIndexRange(&batch, 0, this->m_curSkinSection->m_vertexCount - 1);
    }

    if (faded) {
        M2DepthFade::End();
    }

    if (conformed) {
        M2GroundConform::End();
        // The composite pass drew from its own vertex pointers, and the next batch only rebinds when its model changes.
        if (this->m_curElement->m_flags & M2Element::FLAGS::OPTIMIZED) {
            this->m_curModel->SetIndices();
        } else {
            this->m_curShared->SetIndices();
        }
        this->m_curShared->SetVertices(0);
    }

    if (wxl::seam::Listening(WXL_EV_ModelBatchDrawn)) {
        wxl::seam::M2::DrawBatch::After(this);
    }
#if defined(WOWDECOMP_ARCH_64)
    M2Repeat::Finish(this, repeats);
#endif
}

// VERIFY: eebe62d2 manual
// OFFSET: 0x00820720
void CM2SceneRender::DrawBatchProj() {
    DebugLog("BatchProj: model=%s index=%d", this->m_curModel->m_shared->m_fileNameWithoutPath, this->m_curElement->m_index);

    M2Element* element = this->m_curElement;
    this->m_curBatch = element->m_batch;
    this->m_curSkinSection = element->m_skinSection;

    CAaBox box;
    box.b.x = 0.0f;
    box.b.y = 0.0f;
    box.b.z = 0.0f;
    box.t.x = 0.0f;
    box.t.y = 0.0f;
    box.t.z = 0.0f;
    this->m_curMaterial = &this->m_data->m_materials[this->m_curBatch->m_materialIndex];

    C44Matrix texMatrix;

    if (!this->m_curModel->GetRegionBounds(this->m_curSkinSection, box, texMatrix)) {
        return;
    }

    box.b.z = box.b.z - 2.0f;
    box.t.z = box.t.z + 2.0f;

    C44Matrix depthMatrix;
    depthMatrix.a0 = 0.0f;
    depthMatrix.a1 = 0.0f;
    depthMatrix.a2 = 0.0f;
    depthMatrix.a3 = 0.0f;
    depthMatrix.b0 = 0.0f;
    depthMatrix.b1 = 0.0f;
    depthMatrix.b2 = 0.0f;
    depthMatrix.b3 = 0.0f;
    depthMatrix.c1 = 0.0f;
    depthMatrix.c2 = 0.0f;
    depthMatrix.c3 = 0.0f;
    depthMatrix.d2 = 0.0f;
    depthMatrix.c0 = 1.0f / (box.t.z - box.b.z);
    depthMatrix.d0 = (this->m_scene->m_viewInv.d2 - box.b.z) * depthMatrix.c0;
    depthMatrix.d1 = 0.5f;
    depthMatrix.d3 = 1.0f;

    C3Vector color = this->m_curModel->m_diffuseColor;
    uint32_t colorIndex = this->m_curBatch->m_colorIndex;

    if (colorIndex < this->m_data->m_colors.m_count) {
        const C3Vector& modelColor = this->m_curModel->m_colors[colorIndex].m_colorTrack.m_currentValue;
        color.x = modelColor.x * color.x;
        color.y = modelColor.y * color.y;
        color.z = modelColor.z * color.z;
    }

    color.x = color.x + this->m_curModel->m_emissiveColor.x;
    color.y = color.y + this->m_curModel->m_emissiveColor.y;
    color.z = color.z + this->m_curModel->m_emissiveColor.z;

    CImVector imColor;
    imColor.r = static_cast<uint8_t>(static_cast<int32_t>((color.x >= 0.0f ? (color.x >= 1.0f ? 1.0f : color.x) : 0.0f) * 255.0f));
    imColor.g = static_cast<uint8_t>(static_cast<int32_t>((color.y >= 0.0f ? (color.y >= 1.0f ? 1.0f : color.y) : 0.0f) * 255.0f));
    imColor.b = static_cast<uint8_t>(static_cast<int32_t>((color.z >= 0.0f ? (color.z >= 1.0f ? 1.0f : color.z) : 0.0f) * 255.0f));

    float alpha = this->m_curElement->m_alpha;
    imColor.a = static_cast<uint8_t>(static_cast<int32_t>((alpha < 0.0f ? 0.0f : (alpha >= 1.0f ? 1.0f : alpha)) * 255.0f));

    this->SetupTextures();
    this->SetupLighting();
    this->SetupMaterial();

    CShaderEffect* effect;

    if (g_theGxDevicePtr->m_appRenderStates[GxRs_BlendingMode].m_value.m_data.i[0] == GxBlend_Mod) {
        effect = this->m_curLocalLighting ? this->m_projectedModAddEffect : this->m_projectedModAddUnlitEffect;
    } else {
        effect = this->m_curLocalLighting ? this->m_projectedModModEffect : this->m_projectedModModUnlitEffect;
    }

    effect->SetCurrent();
    this->SetupBillboardView(*reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0));
    CShaderEffect::SetTexMtx_TexGen(GxTexGen_World, texMatrix, 0);
    CShaderEffect::SetTexMtx_TexGen(GxTexGen_World, depthMatrix, 1);
    this->m_scene->m_projectTextureCallback(box, imColor, this->m_curLocalLighting, this->m_scene->m_projectTextureParam, (this->m_curModel->m_runtimeFlags & M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES) != 0);
    g_theGxDevicePtr->XformSetView(s_identity);

    CGxMatrixStack& world = g_theGxDevicePtr->m_xforms[GxXform_World];
    world.m_dirty = 1;
    world.m_flags[world.m_level] &= ~CGxMatrixStack::F_Identity;
    world.m_mtx[world.m_level] = s_identity;
}

// VERIFY: 2ff5e9df manual
// OFFSET: 0x00820AE0
void CM2SceneRender::DrawBatchDoodad(M2Element* elements, uint32_t* indices) {
    DebugLog("BatchDoodad: model=%s index=%d", this->m_curModel->m_shared->m_fileNameWithoutPath, this->m_curElement->m_index);

    M2Element* element = this->m_curElement;
    this->m_curBatch = element->m_batch;
    this->m_curSkinSection = element->m_skinSection;
    this->m_curMaterial = &this->m_data->m_materials[this->m_curBatch->m_materialIndex];
    element->m_effect->SetCurrent();

    this->SetupLighting();
    this->SetupMaterial();
    this->SetupTextures();

    uint32_t total = this->m_curElement->m_count;
    uint32_t instances = this->m_curShared->AllocInstances(total);

    if (instances > total) {
        instances = total;
    }

    this->m_curShared->SetIndices();

    CGxBatch batch;
    batch.m_primType = GxPrim_Triangles;
    batch.m_start = M2SkinSectionDrawStart(*this->m_curSkinSection);
    batch.m_count = 0;
    batch.m_minIndex = 0;
    batch.m_maxIndex = 0;

    if (CShaderEffect::s_enableShaders) {
        this->m_curShared->SetVertices(0);

        for (uint32_t done = 0; done < total; done += instances) {
            if (done + instances > total) {
                instances = total - done;
            }

            if (g_theGxDevicePtr->Caps().BonePalette()) {
                // Not in the original: a device with a bone palette takes every instance's bones
                // there; the instancing budget is the palette's (CM2Shared::InitializeSkinProfile).
                C34Matrix* bones = s_paletteBones;

                for (uint32_t n = 0; n < instances && bones + this->m_curSkinSection->m_boneCount <= s_paletteBones + 256; n++) {
                    bones = M2PaletteBones(bones, elements[indices[done + n]].m_model, this->m_data, this->m_curSkinSection->m_boneComboIndex, this->m_curSkinSection->m_boneCount);
                }

                GxBonePaletteSet(s_paletteBones, static_cast<uint32_t>(bones - s_paletteBones));
                CShaderEffect::SetShaders(this->m_curElement->m_vertexPermute, this->m_curElement->m_pixelPermute);
                // Not in the original: the edge fade (M2EdgeFadeDraw.h), after the instances' bones.
                M2EdgeFadeDraw::SetRows(this);

                batch.m_count = instances * this->m_curSkinSection->m_indexCount;
                GxDrawIndexRange(&batch, 0, instances * this->m_curShared->m_skinData->m_vertices.m_count - 1);
                continue;
            }

            float* constants = g_theGxDevicePtr->ShaderConstantsLock(GxSh_Vertex) + 31 * 4;
            uint32_t registers = 0;

            for (uint32_t n = 0; n < instances; n++) {
                CM2Model* model = elements[indices[done + n]].m_model;

                for (uint32_t i = 0; i < this->m_curSkinSection->m_boneCount; i++) {
                    const C44Matrix& bone = model->m_boneMatrices[this->m_data->m_boneCombos[i + this->m_curSkinSection->m_boneComboIndex]];
                    constants[0] = bone.a0;
                    constants[1] = bone.b0;
                    constants[2] = bone.c0;
                    constants[3] = bone.d0;
                    constants[4] = bone.a1;
                    constants[5] = bone.b1;
                    constants[6] = bone.c1;
                    constants[7] = bone.d1;
                    constants[8] = bone.a2;
                    constants[9] = bone.b2;
                    constants[10] = bone.c2;
                    constants[11] = bone.d2;
                    constants += 12;
                    registers++;
                }
            }

            g_theGxDevicePtr->ShaderConstantsUnlock(GxSh_Vertex, 31, 3 * registers);
            CShaderEffect::SetShaders(this->m_curElement->m_vertexPermute, this->m_curElement->m_pixelPermute);
            // Not in the original: the edge fade (M2EdgeFadeDraw.h), after the instances' bones.
            M2EdgeFadeDraw::SetRows(this);

            batch.m_count = instances * this->m_curSkinSection->m_indexCount;
            GxDrawIndexRange(&batch, 0, instances * this->m_curShared->m_skinData->m_vertices.m_count - 1);
        }
    } else {
        for (uint32_t done = 0; done < total; done += instances) {
            if (done + instances > total) {
                instances = total - done;
            }

            CGxBuf* buf = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, sizeof(CGxVertexPNT0), instances * this->m_curSkinSection->m_vertexCount);
            uint8_t* vertices = reinterpret_cast<uint8_t*>(g_theGxDevicePtr->BufLock(buf));

            if (!vertices) {
                return;
            }

            M2SkinSection* section = this->m_curSkinSection;
            int32_t normalize = section->m_boneCount != 1;

            for (uint32_t n = 0; n < instances; n++) {
                CM2Model* model = elements[indices[done + n]].m_model;
                CM2Model::s_transformVertices[section->m_boneInfluences](model, section, vertices, 0);
                section = this->m_curSkinSection;
                vertices += static_cast<int32_t>(sizeof(CGxVertexPNT0)) * section->m_vertexCount;

                if (!normalize) {
                    const C44Matrix& bone = model->m_boneMatrices[this->m_data->m_boneCombos[section->m_boneComboIndex]];
                    normalize = fabsf(bone.a2 * bone.a2 + bone.a1 * bone.a1 + bone.a0 * bone.a0 - 1.0f) > 0.001f;
                }
            }

            g_theGxDevicePtr->BufUnlock(buf, 0);
            buf->m_hasData = 1;
            GxPrimVertexPtr(buf, GxVBF_PNT);
            GxRsSet(GxRs_NormalizeNormals, normalize);

            batch.m_count = instances * this->m_curSkinSection->m_indexCount;
            GxDrawIndexRange(&batch, 0, instances * this->m_curSkinSection->m_vertexCount - 1);
        }
    }
}

// VERIFY: 96d74aec manual
// OFFSET: 0x00820F40
void CM2SceneRender::DrawRibbon() {
    DebugLog("Ribbon: model=%s index=%d", this->m_curModel->m_shared->m_fileNameWithoutPath, this->m_curElement->m_index);

    this->m_curMaterial = &this->m_data->m_materials[this->m_data->m_ribbons[this->m_curElement->m_index].m_materialIndices[0]];

    // Not in the original: a ribbon of three textures, the three in one pass (M2ParticleLayers.h).
    CTexture* layers[ParticleLayers::LAYERS];
    CShaderEffect* layered = M2ParticleLayers::FindRibbon(this->m_curModel, this->m_curElement->m_index, layers) ? M2ParticleLayers::RibbonEffect() : nullptr;
    CGxTex* second = layered ? TextureGetGxTex(layers[0], 0, nullptr) : nullptr;
    CGxTex* third = layered ? TextureGetGxTex(layers[1], 0, nullptr) : nullptr;
    if (!second || !third) {
        layered = nullptr;
    }

    (layered ? layered : this->m_particleUnlitEffect)->SetCurrent();
    this->SetupTextures();
    this->SetupLighting();
    this->SetupMaterial();
    this->SetupBillboardView(C3Vector(0.0f, 0.0f, 0.0f));
    CShaderEffect::SetTexMtx_Identity(0);

    if (layered) {
        // Not confirmed: the layers repeat past their edge.
        GxTexSetWrap(second, GxTex_Wrap, GxTex_Wrap);
        GxTexSetWrap(third, GxTex_Wrap, GxTex_Wrap);
        g_theGxDevicePtr->RsSet(GxRs_Texture1, second);
        g_theGxDevicePtr->RsSet(GxRs_Texture2, third);
        g_theGxDevicePtr->ShaderConstantsSet(GxSh_Pixel, M2ParticleLayers::COMBINE_REGISTER, ParticleLayers::RIBBON_COMBINE, 1);
    }

    // Not in the original: the ribbon drawn as a curve between its edges (M2RibbonCurve.h).
    CRibbonEmitter::s_curveSteps = M2RibbonCurve::StepsFor(this->m_curModel);
    CRibbonEmitter::s_curvePoints = 0;
    // Not in the original: retail ribbons of an opaque material and an alpha texture drawn additive (RibbonBlend.h).
    CRibbonEmitter::s_retail = M2RibbonCurve::IsRetail(this->m_curModel);
    // Not in the original: the depth fade (M2DepthFade.h).
    const bool faded = M2DepthFade::Begin(this);
    this->m_curModel->m_ribbonEmitters[this->m_curElement->m_index]->Render(this->m_curModel->m_frameOfReference);
    if (faded) {
        M2DepthFade::End();
    }
    CRibbonEmitter::s_curveSteps = 0;
    CRibbonEmitter::s_retail = false;
    M2RibbonCurve::Drawn(this->m_curModel, this->m_curElement->m_index, CRibbonEmitter::s_curveEdges, CRibbonEmitter::s_curvePoints);

    if (layered) {
        g_theGxDevicePtr->RsSet(GxRs_Texture1, nullptr);
        g_theGxDevicePtr->RsSet(GxRs_Texture2, nullptr);
    }
    g_theGxDevicePtr->XformSetView(s_identity);

    CGxMatrixStack& world = g_theGxDevicePtr->m_xforms[GxXform_World];
    world.m_dirty = 1;
    world.m_flags[world.m_level] &= ~CGxMatrixStack::F_Identity;
    world.m_mtx[world.m_level] = s_identity;
}

// VERIFY: 693b5e5e manual
// OFFSET: 0x00821040
void CM2SceneRender::RenderBatchedParticle(CParticleEmitter2* emitter, CGxBuf* buf, EGxVertexBufferFormat format, uint32_t vertexCount, uint32_t indexCount) {
    CShaderEffect* effect = (emitter->m_params.m_material.m_flags & CParticleMat::FLAGS::LIT) ? this->m_particleEffect : this->m_particleUnlitEffect;

    g_theGxDevicePtr->RsSet(GxRs_Texture0, TextureGetGxTex(emitter->m_texture, 0, nullptr));
    GxRsSet(GxRs_Texture1, nullptr);
    effect->SetCurrent();
    this->SetupLighting();
    this->SetupMaterial();
    SetupParticleFade(emitter);
    // Not in the original: the depth fade (M2DepthFade.h).
    const bool faded = M2DepthFade::Begin(this);
    CParticleEmitter2::RenderParticleVertices(buf, format, vertexCount, indexCount);
    if (faded) {
        M2DepthFade::End();
    }
}

// How many particle emitters from index on are drawn together as one batch, and the corners and
// indices they need. Split out of DrawBatchedParticle (unchanged) so the particle preparation below
// can repeat exactly the same grouping.
static uint32_t CountParticleBatch(uint32_t index, M2Element* elements, uint32_t* indices, uint32_t count, uint32_t* outVertices, uint32_t* outIndexCount) {
    uint32_t* first = &indices[index];
    M2Element* element = &elements[*first];
    CParticleEmitter2* emitter = element->m_emitter;
    EGxVertexBufferFormat format = (emitter->m_params.m_material.m_flags & CParticleMat::FLAGS::LIT) ? GxVBF_PNCT : GxVBF_PCT;
    uint32_t vertexSize = GxVertexSize(format);
    uint32_t materialFlags = emitter->m_params.m_material.m_flags;
    uint32_t materialBlend = emitter->m_params.m_material.m_blendMode;
    CM2Lighting* lighting = element->m_model->m_currentLighting;
    uint32_t live = emitter->m_liveList.m_count;
    uint32_t maxVertices = 0x100000 / vertexSize;
    CTexture* texture = emitter->m_texture;
    uint32_t particles = 0x4000 / emitter->m_vertsPerParticle;

    if (particles >= live) {
        particles = live;
    }

    uint32_t vertices = particles * emitter->m_vertsPerParticle;

    if (0x4000 / emitter->m_vertsPerParticle < live) {
        live = 0x4000 / emitter->m_vertsPerParticle;
    }

    uint32_t indexCount = live * emitter->m_indicesPerParticle;
    uint32_t batched = 1;

    for (uint32_t i = index + 1; i < count; i++) {
        M2Element* other = &elements[indices[i]];

        if (other->m_type != M2_ELEMENT_PARTICLE) {
            break;
        }

        CParticleEmitter2* otherEmitter = other->m_emitter;
        uint32_t otherParticles = 0x4000 / otherEmitter->m_vertsPerParticle;
        uint32_t otherLive = otherEmitter->m_liveList.m_count;

        if (otherParticles >= otherLive) {
            otherParticles = otherLive;
        }

        uint32_t otherVertices = otherParticles * otherEmitter->m_vertsPerParticle;

        if (0x4000 / otherEmitter->m_vertsPerParticle < otherLive) {
            otherLive = 0x4000 / otherEmitter->m_vertsPerParticle;
        }

        uint32_t otherIndices = otherLive * otherEmitter->m_indicesPerParticle;

        if (otherEmitter->m_params.m_material.m_blendMode != materialBlend) {
            break;
        }

        // Not in the original: one blend factor per draw (ParticleFade.h).
        if (!ParticleFade::SameDraw(materialBlend, emitter->m_alphaScale, otherEmitter->m_alphaScale)) {
            break;
        }

        BOOL lit = otherEmitter->m_params.m_material.m_flags & CParticleMat::FLAGS::LIT;

        if (lit != (materialFlags & CParticleMat::FLAGS::LIT) || ((otherEmitter->m_params.m_material.m_flags ^ materialFlags) & CParticleMat::FLAGS::FOGGED) || ((otherEmitter->m_params.m_material.m_flags ^ materialFlags) & CParticleMat::FLAGS::DEPTH_WRITE)) {
            break;
        }

        if ((reinterpret_cast<intptr_t>(otherEmitter->m_texture) - reinterpret_cast<intptr_t>(texture)) >> 2) {
            break;
        }

        if (otherVertices + vertices > maxVertices) {
            break;
        }

        if (indexCount + otherIndices > 0x20000 || (lit && !CM2SceneRender::LightingColorsMatch(other->m_model->m_currentLighting, lighting))) {
            break;
        }

        batched++;
        vertices += otherVertices;
        indexCount += otherIndices;
    }

    *outVertices = vertices;
    *outIndexCount = indexCount;
    return batched;
}

// VERIFY: 1504273d manual
// OFFSET: 0x00821100
uint32_t CM2SceneRender::DrawBatchedParticle(uint32_t index, M2Element* elements, uint32_t* indices, uint32_t count) {
    uint32_t* first = &indices[index];
    M2Element* element = &elements[*first];
    CParticleEmitter2* emitter = element->m_emitter;
    EGxVertexBufferFormat format = (emitter->m_params.m_material.m_flags & CParticleMat::FLAGS::LIT) ? GxVBF_PNCT : GxVBF_PCT;
    uint32_t vertexSize = GxVertexSize(format);
    uint32_t vertices = 0;
    uint32_t indexCount = 0;
    uint32_t batched = CountParticleBatch(index, elements, indices, count, &vertices, &indexCount);

    if (!vertices || !indexCount) {
        return 0;
    }

    DebugLog("ParticleBatch");

    CGxMatrixStack& viewStack = g_theGxDevicePtr->m_xforms[GxXform_View];
    C44Matrix view = viewStack.m_mtx[viewStack.m_level];
    this->SetupBillboardView(*reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0));

    CGxBuf* buf = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, vertexSize, vertices);
    uint8_t* data = reinterpret_cast<uint8_t*>(g_theGxDevicePtr->BufLock(buf));
    uint32_t renderedVertices = 0;
    uint32_t renderedIndices = 0;

    for (uint32_t i = 0; i < batched; i++) {
        emitter = elements[first[i]].m_emitter;
#if WXL_PARTICLE_PREP
        // Already worked out on the worker threads before this pass: copy it in.
        if (const uint8_t* prepared = ParticlePrep::Find(emitter)) {
            emitter->m_batchFlags ^= ((i == 0 ? 1u : 0u) ^ emitter->m_batchFlags) & 0x1;
            std::memcpy(data, prepared, vertexSize * emitter->m_renderedParticles * emitter->m_vertsPerParticle);
        } else
#endif
        emitter->Render(this->m_curModel->m_frameOfReference, data, i == 0);
        renderedVertices += emitter->m_renderedParticles * emitter->m_vertsPerParticle;
        data += vertexSize * emitter->m_renderedParticles * emitter->m_vertsPerParticle;
        renderedIndices += emitter->m_renderedParticles * emitter->m_indicesPerParticle;
    }

    g_theGxDevicePtr->BufUnlock(buf, 0);
    buf->m_hasData = 1;

    if (renderedVertices && renderedIndices) {
        this->RenderBatchedParticle(emitter, buf, format, renderedVertices, renderedIndices);
    }

    g_theGxDevicePtr->XformSetView(view);

    return batched - 1;
}

// VERIFY: 8d8a4c2d manual
// OFFSET: 0x008214E0
uint32_t CM2SceneRender::DrawParticle(uint32_t index, M2Element* elements, uint32_t* indices, uint32_t count) {
    CParticleEmitter2* emitter = this->m_curElement->m_emitter;
    uint32_t flags = emitter->m_params.m_material.m_flags;
    M2Material material;
    material.m_flags = M2Material::FLAGS::TWO_SIDED;

    if (!(flags & CParticleMat::FLAGS::LIT)) {
        material.m_flags = M2Material::FLAGS::UNLIT_TWO_SIDED;
    }

    if (!(flags & CParticleMat::FLAGS::FOGGED)) {
        material.m_flags |= M2Material::FLAGS::UNFOGGED;
    }

    if (!(flags & CParticleMat::FLAGS::DEPTH_WRITE)) {
        material.m_flags |= M2Material::FLAGS::NO_DEPTH_WRITE;
    }

    material.m_blendMode = static_cast<M2BLEND>(ParticleBlendToM2Blend(emitter->m_params.m_material.m_blendMode));

    this->m_curMaterial = &material;
    this->m_prevMaterial = nullptr;

    if (this->DrawLayeredParticle(emitter)) {
        return 0;
    }

    if (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES) {
        return this->DrawBatchedParticle(index, elements, indices, count);
    }

    CGxTex* gxTex = TextureGetGxTex(emitter->m_texture, 0, nullptr);

    if (!gxTex) {
        return 0;
    }

    DebugLog("Particle: model=%s", this->m_curModel->m_shared->m_fileNameWithoutPath);

    CShaderEffect* effect = (emitter->m_params.m_material.m_flags & CParticleMat::FLAGS::LIT) ? this->m_particleEffect : this->m_particleUnlitEffect;
    g_theGxDevicePtr->RsSet(GxRs_Texture0, gxTex);
    GxRsSet(GxRs_Texture1, nullptr);
    effect->SetCurrent();
    this->SetupLighting();
    this->SetupMaterial();
    SetupParticleFade(emitter);
    this->SetupBillboardView(*reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0));
    // Not in the original: the depth fade (M2DepthFade.h).
    const bool faded = M2DepthFade::Begin(this);
    emitter->Render(this->m_curModel->m_frameOfReference, nullptr, 1);
    if (faded) {
        M2DepthFade::End();
    }
    g_theGxDevicePtr->XformSetView(s_identity);

    CGxMatrixStack& world = g_theGxDevicePtr->m_xforms[GxXform_World];
    world.m_dirty = 1;
    world.m_flags[world.m_level] &= ~CGxMatrixStack::F_Identity;
    world.m_mtx[world.m_level] = s_identity;

    return 0;
}

bool CM2SceneRender::DrawLayeredParticle(CParticleEmitter2* emitter) {
    ParticleLayers::Layers layers;
    CTexture* textures[ParticleLayers::LAYERS];
    if (!M2ParticleLayers::Find(this->m_curModel, emitter, layers, textures)) {
        return false;
    }

    CShaderEffect* effect = M2ParticleLayers::Effect();
    CGxTex* first = TextureGetGxTex(emitter->m_texture, 0, nullptr);
    CGxTex* second = TextureGetGxTex(textures[0], 0, nullptr);
    CGxTex* third = TextureGetGxTex(textures[1], 0, nullptr);
    if (!effect || !first || !second || !third) {
        return false;
    }

    // Not confirmed: the layers scroll past their edge, so they repeat.
    GxTexSetWrap(second, GxTex_Wrap, GxTex_Wrap);
    GxTexSetWrap(third, GxTex_Wrap, GxTex_Wrap);
    g_theGxDevicePtr->RsSet(GxRs_Texture0, first);
    g_theGxDevicePtr->RsSet(GxRs_Texture1, second);
    g_theGxDevicePtr->RsSet(GxRs_Texture2, third);
    effect->SetCurrent();
    this->SetupLighting();
    this->SetupMaterial();
    SetupParticleFade(emitter);
    this->SetupBillboardView(*reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0));
    g_theGxDevicePtr->ShaderConstantsSet(GxSh_Pixel, M2ParticleLayers::COMBINE_REGISTER, layers.combine, 1);

    CParticleEmitter2::s_layeredBuild = { &layers, M2ParticleLayers::PARTICLE_NORMAL_REGISTER };
    // The depth fade (M2DepthFade.h).
    const bool faded = M2DepthFade::Begin(this);
    emitter->Render(this->m_curModel->m_frameOfReference, nullptr, 1);
    if (faded) {
        M2DepthFade::End();
    }
    CParticleEmitter2::s_layeredBuild = {};

    g_theGxDevicePtr->XformSetView(s_identity);
    CGxMatrixStack& world = g_theGxDevicePtr->m_xforms[GxXform_World];
    world.m_dirty = 1;
    world.m_flags[world.m_level] &= ~CGxMatrixStack::F_Identity;
    world.m_mtx[world.m_level] = s_identity;

    g_theGxDevicePtr->RsSet(GxRs_Texture1, nullptr);
    g_theGxDevicePtr->RsSet(GxRs_Texture2, nullptr);
    return true;
}

// VERIFY: fdd10672 auto
// OFFSET: 0x00823070
void CM2SceneRender::BeginFixed(const C3Vector& position) {
    this->SetupTextures();
    this->SetupLighting();
    this->SetupMaterial();
    g_theGxDevicePtr->RsSet(GxRs_VertexShader, nullptr);
    g_theGxDevicePtr->RsSet(GxRs_PixelShader, nullptr);
    this->SetupBillboardView(position);
    g_theGxDevicePtr->RsPush();
}

// VERIFY: 10b5aef5 auto
// OFFSET: 0x008230D0
void CM2SceneRender::DrawCallback() {
    DebugLog("Callback");

    this->BeginFixed(C3Vector(0.0f, 0.0f, 0.0f));
    this->m_curModel->m_drawCallback(this->m_curModel, this->m_curModel->m_currentLighting, this->m_curModel->m_drawArg);
    CM2SceneRender::EndFixed();
    CShaderEffect::UpdateProjMatrix();
}

// VERIFY: ae7d8da4 manual
// OFFSET: 0x00823130
void CM2SceneRender::Draw(M2PASS pass, M2Element* elements, uint32_t* indices, uint32_t count) {
    if (!count) {
        return;
    }

    g_theGxDevicePtr->RsPush();

    CGxMatrixStack& viewStack = g_theGxDevicePtr->m_xforms[GxXform_View];
    C44Matrix view = viewStack.m_mtx[viewStack.m_level];

    for (uint32_t xf = GxXform_Tex0; xf <= GxXform_World; xf++) {
        g_theGxDevicePtr->XformPush(static_cast<EGxXform>(xf));
    }

    g_theGxDevicePtr->XformSetView(s_identity);

    CGxMatrixStack& world = g_theGxDevicePtr->m_xforms[GxXform_World];
    world.m_dirty = 1;
    world.m_flags[world.m_level] &= ~CGxMatrixStack::F_Identity;
    world.m_mtx[world.m_level] = s_identity;

    GxRsSet(GxRs_DepthFunc, GxCmp_LEqual);
    GxRsSet(GxRs_PolygonOffset, 0);
    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_Fog, 0);
    GxRsSet(GxRs_MatSpecularExp, 0.0f);

    if (CShaderEffect::s_enableShaders) {
        C44Matrix projection = g_theGxDevicePtr->m_projNative;

        if (g_theGxDevicePtr->DeviceApi() == GxApi_OpenGl) {
            projection.c0 = projection.c0 * -1.0f;
            projection.c1 = projection.c1 * -1.0f;
            projection.c2 = projection.c2 * -1.0f;
            projection.c3 = -1.0f * projection.c3;
        }

        this->m_matrix = projection.Inverse(projection.Determinant());
        this->m_matrix = this->m_matrix.Transpose();
        CShaderEffect::UpdateProjMatrix();
        CShadowCache::SetShadowMapGenericGlobal();
    }

    this->m_pass = pass;

#if WXL_PARTICLE_PREP
    ParticlePrep::DrawScope prepScope;
    if (prepScope.outermost && (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES)) {
        this->PrepareParticles(elements, indices, count);
    }
#endif

    for (uint32_t i = 0; i < count; i++) {
        M2Element* element = &elements[indices[i]];

        if (element->m_type != M2_ELEMENT_DOODAD_BATCH && (element->m_model->m_runtimeFlags & M2_FLAGS::M2_CULLED) && element->m_type != M2_ELEMENT_PARTICLE) {
            continue;
        }

        this->m_curElement = element;
        this->m_curType = element->m_type;
        this->m_curModel = element->m_model;
        this->m_curShared = this->m_curModel->m_shared;
        this->m_curLocalLighting = 1;
        this->m_curFogMode = FOG_LIGHTING_COLOR;
        this->m_curBatch = nullptr;
        this->m_curSkinSection = nullptr;
        this->m_curLighting = this->m_curModel->m_currentLighting;
        this->m_curMaterial = &this->m_defaultMaterial;
        this->m_data = this->m_curShared->m_data;
        this->m_cache->LinkToSharedUpdateList(this->m_curShared);

        switch (this->m_curElement->m_type) {
            // Each kind of model drawing timed on its own (shown in Logs/FrameStutter.log).
            case M2_ELEMENT_BATCH: {
                WXL_FRAME_HOT("M2.Models");
#if defined(WOWDECOMP_ARCH_64)
                M2Repeat::SetList(pass, elements, indices, i, count);
                this->DrawBatch();
                i += M2Repeat::Consumed(); // copies drawn with it: this piece of the next models
#else
                this->DrawBatch();
#endif
                break;
            }
            case M2_ELEMENT_PROJECTED_BATCH: {
                WXL_FRAME_HOT("M2.ModelsProjected");
                this->DrawBatchProj();
                break;
            }
            case M2_ELEMENT_DOODAD_BATCH: {
                WXL_FRAME_HOT("M2.Doodads");
                this->DrawBatchDoodad(elements, &indices[i]);
                i += this->m_curElement->m_count - 1;
                break;
            }
            case M2_ELEMENT_RIBBON: {
                WXL_FRAME_HOT("M2.Ribbons");
                this->DrawRibbon();
                break;
            }
            case M2_ELEMENT_PARTICLE: {
                WXL_FRAME_HOT("M2.Particles");
                i += this->DrawParticle(i, elements, indices, count);
                break;
            }
            case M2_ELEMENT_CALLBACK: {
                WXL_FRAME_HOT("M2.Callbacks");
                this->DrawCallback();
                break;
            }
            default:
                continue;
        }

        this->m_prevElement = this->m_curElement;
        this->m_prevType = this->m_curType;
        this->m_prevModel = this->m_curModel;
        this->m_prevShared = this->m_curShared;
        this->m_curLighting = this->m_prevLighting;
        this->m_prevLocalLighting = this->m_curLocalLighting;
        this->m_prevFogMode = this->m_curFogMode;
        this->m_prevBatch = this->m_curBatch;
        this->m_prevSkinSection = this->m_curSkinSection;
        this->m_prevMaterial = this->m_curMaterial;
    }

    for (uint32_t xf = GxXform_Tex0; xf <= GxXform_World; xf++) {
        CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[xf];

        if (stack.m_level) {
            stack.m_level--;
        }

        stack.m_dirty = 1;
    }

    g_theGxDevicePtr->XformSetView(view);
    g_theGxDevicePtr->RsPop();
    GxRsSet(GxRs_Fog, 0);
}

#if defined(WOWDECOMP_ARCH_64)
// ---------------------------------------------------------------------------------------------
// WraithEngine Stage B1.1 (not in the original, x64 only): the "direct piece" builder, in its
// check-only form. For an ordinary model piece (DrawBatch, shaders, the bone palette) it works
// out, from the model's own data and the state before the piece, everything the original's setup
// (SetupLighting, SetupMaterial, SetupTextures, the bones, the buffers, SetShaders) leaves in the
// device; once the original has set it up, the two are compared and every difference is counted
// and written to Logs\DirectCheck.log. Nothing drawn changes. WXL_DIRECT_CHECK=1 turns it on.
// The builder copies the original's arithmetic expression for expression, its skip conditions
// included, so the values match to the bit.
// ---------------------------------------------------------------------------------------------
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include "WarcraftXL/FrameBreakdown.h"

namespace M2Direct {
    struct State {
        float       vs[32][4];      // vertex registers c0..c31 (the builder writes c6..c13, c17..c30)
        float       ps[4][4];       // pixel registers c0..c3 (c2 fog colour and alpha reference, c3 shadow plane)
        intptr_t    rs[GxRenderStates_Last];
        bool        rsSet[GxRenderStates_Last];
        C4Plane     clip;
        // CShaderEffect's statics the setup reads and writes
        int32_t     useAlphaRef;
        C4Vector    fogColorAlphaRef;
        C4Vector    fogParams;
        C3Vector    sunDir;
        C3Vector    sunAmbient;
        C3Vector    sunDiffuse;
        C3Vector    sunSpec;
        int32_t     lightEnabled;
        uint32_t    localLightCount;
        uint32_t    shadowValue;
        LocalLights localLights;
        // expected wrap of the stage 0/1 textures (-1: none expected)
        int32_t     wrapU[2];
        int32_t     wrapV[2];
        int32_t     localLighting;  // this piece's m_curLocalLighting
    };

    bool Enabled() {
        static int s_on = -1;
        if (s_on < 0) {
            char value[8];
            size_t got = 0;
            s_on = getenv_s(&got, value, sizeof(value), "WXL_DIRECT_CHECK") == 0 && got > 0 && value[0] == '1';
        }
        return s_on != 0;
    }

    State  s_expected;
    bool   s_armed = false;

    void SetRs(State& s, EGxRenderState which, intptr_t value) {
        s.rs[which] = value;
        s.rsSet[which] = true;
    }
    void SetRsP(State& s, EGxRenderState which, const void* value) {
        SetRs(s, which, reinterpret_cast<intptr_t>(value));
    }
    void SetVs(State& s, uint32_t row, const float* values, uint32_t count) {
        for (uint32_t r = 0; r < count; r++) {
            if (row + r < 32) {
                memcpy(s.vs[row + r], values + r * 4, sizeof(float) * 4);
            }
        }
    }
    void SetPs(State& s, uint32_t row, const float* values) {
        if (row < 4) {
            memcpy(s.ps[row], values, sizeof(float) * 4);
        }
    }

    // The state before the piece, as the device and CShaderEffect hold it.
    void Capture(State& s) {
        memcpy(s.vs, &CGxDevice::s_shadowConstants[1].constants[0], sizeof(s.vs));
        memcpy(s.ps, &CGxDevice::s_shadowConstants[0].constants[0], sizeof(s.ps));
        for (uint32_t i = 0; i < GxRenderStates_Last; i++) {
            s.rs[i] = reinterpret_cast<intptr_t>(g_theGxDevicePtr->m_appRenderStates[i].m_value.m_data.p);
            s.rsSet[i] = false;
        }
        s.clip = g_theGxDevicePtr->m_clipPlane[0];
        s.useAlphaRef = CShaderEffect::s_useAlphaRef;
        s.fogColorAlphaRef = CShaderEffect::s_fogColorAlphaRef;
        s.fogParams = CShaderEffect::s_fogParams;
        s.sunDir = CShaderEffect::s_sunDir;
        s.sunAmbient = CShaderEffect::s_sunAmbient;
        s.sunDiffuse = CShaderEffect::s_sunDiffuse;
        s.sunSpec = CShaderEffect::s_sunSpec;
        s.lightEnabled = CShaderEffect::s_lightEnabled;
        s.localLightCount = CShaderEffect::s_localLightCount;
        s.shadowValue = CShaderEffect::s_shadowValue;
        s.localLights = CShaderEffect::s_localLights;
        s.wrapU[0] = s.wrapU[1] = s.wrapV[0] = s.wrapV[1] = -1;
        s.localLighting = 1;
    }

    // CShaderEffect::SetAlphaRef
    void SetAlphaRef(State& s, float alphaRef) {
        s.fogColorAlphaRef.w = alphaRef;
        if (!s.useAlphaRef) {
            SetPs(s, 2, &s.fogColorAlphaRef.x);
            return;
        }
        float value = alphaRef * 255.0f;
        SetRs(s, GxRs_AlphaRef, static_cast<int32_t>(value));
    }

    // CShaderEffect::SetLocalLighting (shaders on), with CShadowCache::SetShadowMapGenericInterior
    void SetLocalLighting(State& s, CM2Lighting* lighting, int32_t enabled) {
        s.lightEnabled = enabled;
        s.localLightCount = lighting ? lighting->m_lightCount : 0;
        if (!enabled) {
            return;
        }

        s.sunDir = lighting->m_sunDir;
        if (s.sunDir.x != 0.0f || s.sunDir.y != 0.0f || s.sunDir.z != 0.0f) {
            float scale = 1.0 / sqrt(s.sunDir.z * s.sunDir.z + s.sunDir.y * s.sunDir.y + s.sunDir.x * s.sunDir.x);
            s.sunDir.x = s.sunDir.x * scale;
            s.sunDir.y = s.sunDir.y * scale;
            s.sunDir.z = scale * s.sunDir.z;
        }
        s.sunAmbient = lighting->m_sunAmbient;
        float r = lighting->m_sunDiffuse.x;
        float g = lighting->m_sunDiffuse.y;
        float b = lighting->m_sunDiffuse.z;
        s.sunDiffuse.x = r >= 1.0f ? 1.0f : r;
        s.sunDiffuse.y = g >= 1.0f ? 1.0f : g;
        s.sunDiffuse.z = b < 1.0f ? b : 1.0f;

        C4Vector sunDiffuse;
        sunDiffuse.x = s.sunDiffuse.x;
        sunDiffuse.y = s.sunDiffuse.y;
        sunDiffuse.z = s.sunDiffuse.z;
        sunDiffuse.w = s.sunAmbient.x;
        C4Vector sunAmbient;
        sunAmbient.x = s.sunAmbient.x;
        sunAmbient.y = s.sunAmbient.y;
        sunAmbient.z = s.sunAmbient.z;
        sunAmbient.w = s.sunDir.x;
        C4Vector sunDir;
        sunDir.x = s.sunDir.x;
        sunDir.y = s.sunDir.y;
        sunDir.z = s.sunDir.z;
        sunDir.w = s.sunSpec.x;
        SetVs(s, 10, &sunDiffuse.x, 1);
        SetVs(s, 11, &sunAmbient.x, 1);
        SetVs(s, 12, &sunDir.x, 1);

        if (s.localLightCount) {
            CShaderEffect::ComputeLocalLights(&s.localLights, s.localLightCount, lighting->m_lights, nullptr);
            SetVs(s, 17, reinterpret_cast<const float*>(&s.localLights), sizeof(LocalLights) / sizeof(C4Vector));
        }

        // CShadowCache::SetShadowMapGenericInterior(lighting->m_flags & 8)
        if (CShadowCache::s_recreateTextures || CShadowCache::s_shadowMode <= SHADOW_LOWEST) {
            return;
        }
        const C4Vector* cutoffPlane = &CShadowCache::s_cutoffPlane;
        CGxTex* texture = TextureGetGxTex(CShadowCache::s_intDynShadow, 1, nullptr);
        if (!(lighting->m_flags & 8)) {
            texture = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[CShaderEffect::s_usePcfFiltering], 1, nullptr);
            if (CShadowCache::s_shadowMode > SHADOW_MEDIUM) {
                cutoffPlane = &CShadowCache::s_cutoffPlaneDefault;
            }
        }
        SetPs(s, 3, &cutoffPlane->x);
        SetRsP(s, GxRs_Texture4, texture);
    }

    // CShaderEffect::SetFogParams (shaders on)
    void SetFogParams(State& s, float start, float end, float density, const CImVector& color) {
        s.fogColorAlphaRef.x = color.r * (1.0f / 255.0f);
        s.fogColorAlphaRef.y = color.g * (1.0f / 255.0f);
        s.fogColorAlphaRef.z = (1.0f / 255.0f) * color.b;
        double scale = 1.0 / (end - start);
        s.fogParams.x = -(CShaderEffect::s_fogMul * scale);
        s.fogParams.y = end * scale;
        s.fogParams.z = density;
        s.fogParams.w = 0.0f;
        if (!g_theGxDevicePtr->Caps().unk_0134) {
            SetPs(s, 2, &s.fogColorAlphaRef.x);
            return;
        }
        SetRs(s, GxRs_FogColor, *reinterpret_cast<const int32_t*>(&color));
    }

    // CShaderEffect::SetFogEnabled (shaders on)
    void SetFogEnabled(State& s, int32_t enabled) {
        if (enabled && g_theGxDevicePtr->MasterEnable(GxMasterEnable_Fog)) {
            SetVs(s, 30, &s.fogParams.x, 1);
            if (!g_theGxDevicePtr->Caps().unk_0138) {
                return;
            }
            SetRs(s, GxRs_Fog, 1);
            return;
        }
        if (g_theGxDevicePtr->Caps().unk_0138) {
            SetRs(s, GxRs_Fog, 0);
        } else {
            float fogParams[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
            SetVs(s, 30, fogParams, 1);
        }
    }

    // CM2SceneRender::SetupLighting
    void Lighting(const CM2SceneRender* r, State& s) {
        M2Material* material = r->m_curMaterial;
        CM2Lighting* lighting = r->m_curLighting;
        int32_t localLighting = !(material->m_flags & 1) && s_localLighting[material->m_blendMode];
        s.localLighting = localLighting;
        SetLocalLighting(s, lighting, localLighting);
        s.shadowValue = r->m_curElement->m_shadowValue;

        uint32_t fogMode;
        if ((material->m_flags & 2) || lighting->m_fogScale <= 0.0f) {
            fogMode = 0;
        } else {
            fogMode = s_fogModes[material->m_blendMode];
        }

        if (fogMode) {
            uint32_t color = 0;
            switch (fogMode) {
                case 1: {
                    const C3Vector& fogColor = lighting->m_fogColor;
                    uint8_t b = fogColor.z > 0.0f ? static_cast<uint8_t>(fogColor.z < 1.0f ? fogColor.z * 255.0f + 0.5f : 255.0f) : 0;
                    uint8_t g = fogColor.y > 0.0f ? static_cast<uint8_t>(1.0f > fogColor.y ? fogColor.y * 255.0f + 0.5f : 255.0f) : 0;
                    uint8_t rr = 0.0f < fogColor.x ? static_cast<uint8_t>(1.0f > fogColor.x ? 255.0f * fogColor.x + 0.5f : 255.0f) : 0;
                    color = 0xFF000000 | (rr << 16) | (g << 8) | b;
                    break;
                }
                case 2: color = 0; break;
                case 3: color = 0xFFFFFF; break;
                case 4: color = 0x808080; break;
                default: break;
            }
            SetFogParams(s, lighting->m_fogStart, lighting->m_fogEnd, lighting->m_fogDensity, *reinterpret_cast<CImVector*>(&color));
            SetFogEnabled(s, 1);
        } else {
            SetFogEnabled(s, 0);
        }

        if (r->m_curType == r->m_prevType && r->m_curModel == r->m_prevModel && r->m_curLighting == r->m_prevLighting && !((r->m_curElement->m_flags ^ r->m_prevElement->m_flags) & 2)) {
            return;
        }

        if (r->m_curElement->m_flags & 2) {
            C4Vector plane;
            plane.x = lighting->m_liquidPlane.n.x;
            plane.y = lighting->m_liquidPlane.n.y;
            plane.z = lighting->m_liquidPlane.n.z;
            plane.w = lighting->m_liquidPlane.d;
            if (g_theGxDevicePtr->DeviceApi()) {
                plane = plane * r->m_matrix;
            }
            if (r->m_pass == M2PASS_2) {
                plane.x = -plane.x;
                plane.y = -plane.y;
                plane.z = -plane.z;
                plane.w = -plane.w;
            }
            s.clip = *reinterpret_cast<C4Plane*>(&plane);
            SetRs(s, GxRs_ClipPlaneMask, 1);
        } else {
            SetRs(s, GxRs_ClipPlaneMask, 0);
        }
    }

    // CM2SceneRender::SetupMaterial (shaders on)
    void Material(const CM2SceneRender* r, State& s) {
        const M2Element* cur = r->m_curElement;
        const M2Element* prev = r->m_prevElement;
        if (r->m_curType != r->m_prevType || r->m_curMaterial != r->m_prevMaterial || ((prev->m_flags ^ cur->m_flags) & 1) || prev->m_alpha != cur->m_alpha) {
            int32_t blend;
            if (cur->m_flags & 1) {
                blend = r->m_curMaterial->m_blendMode == M2BLEND_ALPHA_KEY;
            } else {
                blend = s_blendModes[r->m_pass][r->m_curMaterial->m_blendMode];
            }
            SetRs(s, GxRs_ColorWrite, (cur->m_flags & 1) ? 0 : 15);
            SetRs(s, GxRs_BlendingMode, blend);
            float alphaRef;
            if (r->m_curMaterial->m_blendMode == M2BLEND_OPAQUE || r->m_curMaterial->m_blendMode == M2BLEND_BLEND_ADD) {
                alphaRef = 0.0f;
            } else if (r->m_curMaterial->m_blendMode == M2BLEND_ALPHA_KEY) {
                alphaRef = cur->m_alpha * 0.87843138f;
            } else {
                alphaRef = 0.0039215689f;
            }
            SetAlphaRef(s, alphaRef);
        }

        if (r->m_curType != r->m_prevType || r->m_curMaterial != r->m_prevMaterial) {
            SetRs(s, GxRs_Culling, !(r->m_curMaterial->m_flags & 4));
            SetRs(s, GxRs_DepthTest, !(r->m_curMaterial->m_flags & 8));
            SetRs(s, GxRs_DepthWrite, !(r->m_curMaterial->m_flags & 0x10));
        }

        float scale = 1.0f;
        // (element types above 2 never come here: this is DrawBatch's type 0)
        if (r->m_curType == r->m_prevType && r->m_curShared == r->m_prevShared && s.localLighting == r->m_prevLocalLighting && r->m_curMaterial->m_blendMode == r->m_prevMaterial->m_blendMode && r->m_prevBatch && r->m_curBatch->m_colorIndex == r->m_prevBatch->m_colorIndex && prev->m_alpha == cur->m_alpha) {
            if (!(r->m_curModel->m_diffuseColor != r->m_prevModel->m_diffuseColor) && !(r->m_curModel->m_emissiveColor != r->m_prevModel->m_emissiveColor)) {
                return;
            }
            scale = 1.0f;
        }

        C3Vector diffuse = r->m_curModel->m_diffuseColor;
        C3Vector emissive = r->m_curModel->m_emissiveColor;
        M2BLEND blend = r->m_curMaterial->m_blendMode;
        if (blend == M2BLEND_MOD || blend == M2BLEND_MOD2X) {
            if (blend == M2BLEND_MOD2X) {
                scale = 0.5f;
            }
            diffuse.x = 0.0f;
            diffuse.y = 0.0f;
            diffuse.z = 0.0f;
            emissive.x = scale;
            emissive.y = scale;
            emissive.z = scale;
        } else {
            uint32_t colorIndex = r->m_curBatch->m_colorIndex;
            if (colorIndex < r->m_data->m_colors.m_count) {
                const C3Vector& color = r->m_curModel->m_colors[colorIndex].m_colorTrack.m_currentValue;
                diffuse.x = color.x * diffuse.x;
                diffuse.y = color.y * diffuse.y;
                diffuse.z = color.z * diffuse.z;
            }
            if (!s.localLighting) {
                emissive.x = emissive.x + diffuse.x;
                emissive.y = emissive.y + diffuse.y;
                emissive.z = emissive.z + diffuse.z;
                diffuse.x = 0.0f;
                diffuse.y = 0.0f;
                diffuse.z = 0.0f;
            }
        }
        C4Vector color;
        color.x = diffuse.x;
        color.y = diffuse.y;
        color.z = diffuse.z;
        color.w = cur->m_alpha;
        SetVs(s, 28, &color.x, 1);
        color.x = emissive.x;
        color.y = emissive.y;
        color.z = emissive.z;
        color.w = 0.0f;
        SetVs(s, 29, &color.x, 1);
    }

    // Pieces where one image fills two texture slots with different wraps (the last one set wins).
    uint64_t s_sharedWrap = 0;

    // CM2SceneRender::SetupTextures (type 0, shaders on). The wrap is only expected, not set.
    // The wrap belongs to the image, not the slot: when one image fills several slots, the wrap
    // of the last of them is the one it is drawn with (found by the B1.1 check).
    void Textures(const CM2SceneRender* r, State& s) {
        CGxTex*  slotTex[8] = {};
        int32_t  slotWrap[8] = {};
        uint32_t slots = 0;
        static const float kIdentity[8] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
        M2Batch* batch = r->m_curBatch;
        uint32_t count = M2TextureStages::Bound(batch->m_textureCount, true); // as SetupTextures
        int32_t envSecond = (batch->m_shader & 0x4000) && count == 1;
        uint32_t i = 0;
        if (count) {
            uint32_t shift = 4;
            do {
                uint32_t combo = r->m_data->m_textureCombos[i + batch->m_textureComboIndex];
                CGxTex* gxTex = nullptr;
                CTexture* texture;
                if (combo < r->m_data->m_textures.m_count && (texture = r->m_curModel->m_textures[combo]) != nullptr) {
                    gxTex = TextureGetGxTex(texture, 1, nullptr);
                    if (gxTex) {
                        uint32_t flags = r->m_data->m_textures[combo].m_flags;
                        if (i < 2) {
                            s.wrapU[i] = static_cast<int32_t>(flags & 1);
                            s.wrapV[i] = static_cast<int32_t>((flags >> 1) & 1);
                        }
                        if (i < 8) {
                            slotTex[i]  = gxTex;
                            slotWrap[i] = static_cast<int32_t>(flags & 3);
                            slots       = i + 1;
                        }
                    }
                }
                SetRsP(s, static_cast<EGxRenderState>(GxRs_Texture0 + i), gxTex);

                uint32_t transform = r->m_data->m_textureTransformCombos[i + batch->m_textureTransformComboIndex];
                uint32_t stage = envSecond ? 1 : i;
                uint16_t shader = batch->m_shader;
                if ((shader & 0x8000) || !((shader >> shift) & 8)) {
                    if (transform >= r->m_data->m_textureTransforms.m_count) {
                        SetVs(s, 2 * stage + 6, kIdentity, 2);
                    } else {
                        const C44Matrix& matrix = r->m_curModel->m_textureMatrices[transform];
                        float constants[8] = { matrix.a0, matrix.b0, matrix.c0, matrix.d0, matrix.a1, matrix.b1, matrix.c1, matrix.d1 };
                        SetVs(s, 2 * stage + 6, constants, 2);
                    }
                } else {
                    SetVs(s, 2 * stage + 6, kIdentity, 2);
                }
                shift -= 4;
                i++;
            } while (i < count);
            bool shared = false;
            for (uint32_t a = 0; a < 2 && a < slots; a++) {
                if (!slotTex[a]) {
                    continue;
                }
                for (uint32_t b = slots; b-- > a + 1;) {
                    if (slotTex[b] == slotTex[a]) {
                        if (slotWrap[b] != slotWrap[a]) {
                            shared = true;
                        }
                        s.wrapU[a] = slotWrap[b] & 1;
                        s.wrapV[a] = (slotWrap[b] >> 1) & 1;
                        break;
                    }
                }
            }
            if (shared) {
                s_sharedWrap++;
            }
            if (i >= 2) {
                return;
            }
        }
        do {
            SetRsP(s, static_cast<EGxRenderState>(GxRs_Texture0 + i), nullptr);
            i++;
        } while (i < 2);
    }

    // CShaderEffect::SetShaders (shaders on), with the element's effect as the current one
    void Shaders(const CM2SceneRender* r, State& s) {
        const M2Element* e = r->m_curElement;
        SetRsP(s, GxRs_VertexShader, e->m_effect->m_vertexShaders[e->m_vertexPermute]);
        SetRsP(s, GxRs_PixelShader, e->m_effect->m_pixelShaders[e->m_pixelPermute]);
        int32_t useAlphaRef = (e->m_pixelPermute & 8) == 0;
        if (useAlphaRef == s.useAlphaRef) {
            return;
        }
        s.useAlphaRef = useAlphaRef;
        if (useAlphaRef) {
            float alphaRef = s.fogColorAlphaRef.w * 255.0f;
            SetRs(s, GxRs_AlphaRef, static_cast<int32_t>(alphaRef));
        } else {
            SetPs(s, 2, &s.fogColorAlphaRef.x);
            SetRs(s, GxRs_AlphaRef, 0);
        }
    }

    // --- The check ------------------------------------------------------------------------------

    enum Group { G_Checked, G_Textures, G_Wrap, G_Shaders, G_Material, G_Fog, G_Lighting, G_LocalLights, G_Shadow, G_TexMatrix,
                 G_Colour, G_Clip, G_Bones, G_Buffers, G_Statics, G_Count };
    const char* const kGroupNames[G_Count] = {
        "pieces checked", "textures", "texture wrap", "shaders", "blend/alpha/cull/depth", "fog", "sun lighting", "local lights",
        "shadow map", "texture animation", "colour", "water clip plane", "bones", "buffers", "internal state" };
    uint64_t s_counts[G_Count];
    uint64_t s_piecesWithDifference = 0;
    FILE*    s_log = nullptr;
    uint32_t s_logged = 0;
    uint64_t s_lastSummary = 0;

    void Log(const char* format, ...) {
        if (!s_log) {
            s_log = fopen("Logs\\DirectCheck.log", "w");
            if (!s_log) {
                return;
            }
            fprintf(s_log, "WraithEngine B1.2 direct check: every ordinary model piece's set-up worked out from the model alone,\n"
                           "compared with what the original set. A line per difference (the first 300), and totals every 30 s.\n\n");
        }
        va_list args;
        va_start(args, format);
        vfprintf(s_log, format, args);
        va_end(args);
        fflush(s_log);
    }

    void Summary(bool final) {
        Log("%s: ", final ? "totals at exit" : "totals so far");
        for (uint32_t g = 0; g < G_Count; g++) {
            Log("%s%s %llu", g ? ", " : "", kGroupNames[g], static_cast<unsigned long long>(s_counts[g]));
        }
        Log("; pieces with any difference %llu; pieces with one image in two slots, wraps differing %llu\n",
            static_cast<unsigned long long>(s_piecesWithDifference), static_cast<unsigned long long>(s_sharedWrap));
    }

    struct SummaryAtExit {
        ~SummaryAtExit() {
            if (s_counts[G_Checked]) {
                Summary(true);
            }
        }
    } s_summaryAtExit;

    bool RowsEqual(const float* a, const float* b, uint32_t rows) {
        return memcmp(a, b, rows * 4 * sizeof(float)) == 0;
    }

    void Difference(const CM2SceneRender* r, Group g, uint32_t& mask, const char* what, double expected, double got) {
        if (mask & (1u << g)) {
            return; // one count per piece and group
        }
        mask |= 1u << g;
        s_counts[g]++;
        if (s_logged < 300) {
            s_logged++;
            Log("difference: %-22s %-28s expected %.6g, the original set %.6g (model %s, pass %d, blend %d, flags 0x%X)\n", kGroupNames[g], what,
                expected, got, r->m_curShared->m_fileNameWithoutPath ? r->m_curShared->m_fileNameWithoutPath : "?", static_cast<int>(r->m_pass),
                static_cast<int>(r->m_curMaterial->m_blendMode), r->m_curElement->m_flags);
        }
    }

    // Called by DrawBatch before its set-up: the state before, then the builder's result.
    void Before(const CM2SceneRender* r) {
        s_armed = false;
        if (!Enabled() || !CShaderEffect::s_enableShaders || !g_theGxDevicePtr->Caps().BonePalette() || !r->m_curElement->m_effect) {
            return;
        }
        State& s = s_expected;
        Capture(s);
        Lighting(r, s);
        Material(r, s);
        Textures(r, s);
        Shaders(r, s);
        s_armed = true;
    }

    void CompareRs(const CM2SceneRender* r, uint32_t& mask, Group g, EGxRenderState which, const char* name) {
        const intptr_t got = reinterpret_cast<intptr_t>(g_theGxDevicePtr->m_appRenderStates[which].m_value.m_data.p);
        if (got != s_expected.rs[which]) {
            Difference(r, g, mask, name, static_cast<double>(s_expected.rs[which] & 0xFFFFFFFF), static_cast<double>(got & 0xFFFFFFFF));
        }
    }

    void CompareRows(const CM2SceneRender* r, uint32_t& mask, Group g, bool pixel, uint32_t first, uint32_t rows, const char* name) {
        const float* got = &CGxDevice::s_shadowConstants[pixel ? 0 : 1].constants[first * 4];
        const float* want = pixel ? s_expected.ps[first] : s_expected.vs[first];
        if (!RowsEqual(want, got, rows)) {
            for (uint32_t i = 0; i < rows * 4; i++) {
                if (memcmp(&want[i], &got[i], sizeof(float)) != 0) {
                    char what[48];
                    snprintf(what, sizeof(what), "%s c%u.%c", name, first + i / 4, "xyzw"[i % 4]);
                    Difference(r, g, mask, what, want[i], got[i]);
                    break;
                }
            }
        }
    }

    // Called by DrawBatch once the original has set the piece up, just before it draws.
    void After(const CM2SceneRender* r) {
        if (!s_armed) {
            return;
        }
        s_armed = false;
        uint32_t mask = 0;
        s_counts[G_Checked]++;

        CompareRs(r, mask, G_Textures, GxRs_Texture0, "texture 0");
        CompareRs(r, mask, G_Textures, GxRs_Texture1, "texture 1");
        for (uint32_t i = 0; i < 2; i++) {
            CGxTex* tex = static_cast<CGxTex*>(g_theGxDevicePtr->m_appRenderStates[GxRs_Texture0 + i].m_value.m_data.p);
            if (tex && s_expected.wrapU[i] >= 0 && (static_cast<int32_t>(tex->m_flags.m_wrapU) != s_expected.wrapU[i] || static_cast<int32_t>(tex->m_flags.m_wrapV) != s_expected.wrapV[i])) {
                Difference(r, G_Wrap, mask, i ? "stage 1 wrap" : "stage 0 wrap", s_expected.wrapU[i] * 2 + s_expected.wrapV[i], tex->m_flags.m_wrapU * 2 + tex->m_flags.m_wrapV);
            }
        }
        CompareRs(r, mask, G_Shaders, GxRs_VertexShader, "vertex program");
        CompareRs(r, mask, G_Shaders, GxRs_PixelShader, "pixel program");
        CompareRs(r, mask, G_Material, GxRs_BlendingMode, "blend");
        CompareRs(r, mask, G_Material, GxRs_ColorWrite, "colour write");
        CompareRs(r, mask, G_Material, GxRs_AlphaRef, "alpha reference");
        CompareRs(r, mask, G_Material, GxRs_Culling, "culling");
        CompareRs(r, mask, G_Material, GxRs_DepthTest, "depth test");
        CompareRs(r, mask, G_Material, GxRs_DepthWrite, "depth write");
        CompareRs(r, mask, G_Fog, GxRs_Fog, "fog on");
        CompareRs(r, mask, G_Fog, GxRs_FogColor, "fog colour state");
        CompareRows(r, mask, G_Fog, false, 30, 1, "fog");
        CompareRows(r, mask, G_Fog, true, 2, 1, "fog colour / alpha ref");
        CompareRows(r, mask, G_Lighting, false, 10, 3, "sun");
        CompareRows(r, mask, G_LocalLights, false, 17, 11, "lights");
        CompareRows(r, mask, G_Shadow, true, 3, 1, "shadow plane");
        CompareRs(r, mask, G_Shadow, GxRs_Texture4, "shadow texture");
        CompareRows(r, mask, G_TexMatrix, false, 6, 4, "texture matrices");
        CompareRows(r, mask, G_Colour, false, 28, 2, "diffuse / emissive");
        CompareRs(r, mask, G_Clip, GxRs_ClipPlaneMask, "clip on");
        if (s_expected.rs[GxRs_ClipPlaneMask] && memcmp(&s_expected.clip, &g_theGxDevicePtr->m_clipPlane[0], sizeof(C4Plane)) != 0) {
            Difference(r, G_Clip, mask, "clip plane", s_expected.clip.d, g_theGxDevicePtr->m_clipPlane[0].d);
        }

        // The bones the palette holds: those of this model's bone combination.
        {
            static C34Matrix s_want[256];
            const uint32_t count = r->m_curSkinSection->m_boneCount;
            if (count <= 256) {
                M2PaletteBones(s_want, r->m_curModel, r->m_data, r->m_curSkinSection->m_boneComboIndex, count);
                if (memcmp(s_want, s_paletteBones, count * sizeof(C34Matrix)) != 0) {
                    Difference(r, G_Bones, mask, "bone palette", count, 0);
                }
            }
        }
        // The buffers: the model's own indices (flag 4) or the shared model's; the shared vertices.
        {
            CGxBuf* wantIndices = (r->m_curElement->m_flags & 4) ? r->m_curModel->m_optGeo->m_indexBuf : r->m_curShared->m_indexBuf;
            if (g_theGxDevicePtr->m_primIndexBuf != wantIndices) {
                Difference(r, G_Buffers, mask, "index buffer", 0, 1);
            } else if (g_theGxDevicePtr->m_primVertexBuf != r->m_curShared->m_vertexBuf || g_theGxDevicePtr->m_primVertexFormat != GxVBF_PBNT2) {
                Difference(r, G_Buffers, mask, "vertex buffer", 0, 1);
            }
        }
        // CShaderEffect's own state, which later pieces build on.
        if (CShaderEffect::s_useAlphaRef != s_expected.useAlphaRef || memcmp(&CShaderEffect::s_fogColorAlphaRef, &s_expected.fogColorAlphaRef, sizeof(C4Vector)) != 0 ||
            memcmp(&CShaderEffect::s_fogParams, &s_expected.fogParams, sizeof(C4Vector)) != 0 || CShaderEffect::s_lightEnabled != s_expected.lightEnabled ||
            CShaderEffect::s_localLightCount != s_expected.localLightCount || CShaderEffect::s_shadowValue != s_expected.shadowValue ||
            memcmp(&CShaderEffect::s_sunDir, &s_expected.sunDir, sizeof(C3Vector)) != 0) {
            Difference(r, G_Statics, mask, "CShaderEffect state", 0, 1);
        }

        if (mask) {
            s_piecesWithDifference++;
        }
        const uint64_t now = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
        if (!s_lastSummary) {
            s_lastSummary = now;
        } else if (now - s_lastSummary >= 30000) {
            s_lastSummary = now;
            Summary(false);
        }
    }
}

// ---------------------------------------------------------------------------------------------
// WraithEngine "repeated pieces" (not in the original, x64 Vulkan only). Among the solid pieces
// (pass 0, sorted so that the same piece of the same model file on different creatures comes
// together: see CM2Scene::SortOpaqueGeoBatches), a run of copies is drawn as the first piece's
// draw again for each copy: the renderer reuses everything it worked out for the first and swaps in
// only each copy's vertex registers and bone palette. Each copy's registers come from the B1
// builder (M2Direct, checked equal to the original's setup in 12.7 million pieces), run as the
// original would have run its setup piece after piece; a copy whose render states, pixel
// registers or clip plane would differ from the first ends the run. Afterwards the device and
// CShaderEffect hold what the original's last copy would have left, and the renderer's fields
// name that last copy, so what follows is drawn as before. wxlAB 1 or WXL_REPEATS=0: off.
// ---------------------------------------------------------------------------------------------
#include "WarcraftXL/AbSwitch.h"
#include "WarcraftXL/GxVulkan.h"

bool g_wxlM2GroupRepeats = false; // read by the solid sort (M2Scene.cpp)

namespace M2Repeat {
    constexpr uint32_t kMaxCopies = 64;
    constexpr uint32_t kRows      = 32;

    M2PASS      s_pass     = M2PASS_0;
    M2Element*  s_elements = nullptr;
    uint32_t*   s_indices  = nullptr;
    uint32_t    s_at       = 0;
    uint32_t    s_count    = 0;
    uint32_t    s_consumed = 0;

    M2Direct::State s_state;   // after the last copy taken
    M2Direct::State s_first;   // after the first piece (what every copy must match)
    M2Direct::State s_try;
    float           s_rows[kMaxCopies][kRows][4];
    C34Matrix       s_bones[kMaxCopies * 256]; // copy k's bones at k * (the piece's bone count): packed, as the renderer reads them
    M2Element*      s_copies[kMaxCopies];
    int32_t         s_copyLocal[kMaxCopies];
    decltype(CM2SceneRender::m_curFogMode) s_copyFog[kMaxCopies];
    const wxl_gx_vk_backend* s_vk = nullptr;

    // The renderer's fields the setup reads, kept and put back around the dry runs.
    struct Fields {
        M2Data* data; M2Element* curElement; M2Element* prevElement; decltype(CM2SceneRender::m_curType) curType; decltype(CM2SceneRender::m_prevType) prevType;
        CM2Model* curModel; CM2Model* prevModel; CM2Shared* curShared; CM2Shared* prevShared;
        CM2Lighting* curLighting; CM2Lighting* prevLighting; int32_t curLocalLighting; int32_t prevLocalLighting;
        decltype(CM2SceneRender::m_curFogMode) curFogMode; decltype(CM2SceneRender::m_prevFogMode) prevFogMode; M2Batch* curBatch; M2Batch* prevBatch;
        M2SkinSection* curSkinSection; M2SkinSection* prevSkinSection; M2Material* curMaterial; M2Material* prevMaterial;
    };
    void Save(const CM2SceneRender* r, Fields& f) {
        f = Fields{ r->m_data, r->m_curElement, r->m_prevElement, r->m_curType, r->m_prevType, r->m_curModel, r->m_prevModel,
                    r->m_curShared, r->m_prevShared, r->m_curLighting, r->m_prevLighting, r->m_curLocalLighting, r->m_prevLocalLighting,
                    r->m_curFogMode, r->m_prevFogMode, r->m_curBatch, r->m_prevBatch, r->m_curSkinSection, r->m_prevSkinSection,
                    r->m_curMaterial, r->m_prevMaterial };
    }
    void Load(CM2SceneRender* r, const Fields& f) {
        r->m_data = f.data; r->m_curElement = f.curElement; r->m_prevElement = f.prevElement; r->m_curType = f.curType;
        r->m_prevType = f.prevType; r->m_curModel = f.curModel; r->m_prevModel = f.prevModel; r->m_curShared = f.curShared;
        r->m_prevShared = f.prevShared; r->m_curLighting = f.curLighting; r->m_prevLighting = f.prevLighting;
        r->m_curLocalLighting = f.curLocalLighting; r->m_prevLocalLighting = f.prevLocalLighting; r->m_curFogMode = f.curFogMode;
        r->m_prevFogMode = f.prevFogMode; r->m_curBatch = f.curBatch; r->m_prevBatch = f.prevBatch;
        r->m_curSkinSection = f.curSkinSection; r->m_prevSkinSection = f.prevSkinSection; r->m_curMaterial = f.curMaterial;
        r->m_prevMaterial = f.prevMaterial;
    }

    bool EnvOn() {
        static int s_on = -1;
        if (s_on < 0) {
            char value[8];
            size_t got = 0;
            s_on = !(getenv_s(&got, value, sizeof(value), "WXL_REPEATS") == 0 && got > 0 && value[0] == '0');
        }
        return s_on != 0;
    }

    // Whether copies may be drawn together this frame (the sort asks too).
    bool Wanted() {
        if (!EnvOn() || wxl::ab::Original() || !CShaderEffect::s_enableShaders || M2Direct::Enabled()) {
            return false;
        }
        if (!g_theGxDevicePtr || !g_theGxDevicePtr->Caps().BonePalette()) {
            return false;
        }
        s_vk = WarcraftXL::GxVulkan();
        return s_vk && s_vk->draw_repeats && s_vk->draw_repeats_done;
    }

    void SetList(M2PASS pass, M2Element* elements, uint32_t* indices, uint32_t at, uint32_t count) {
        s_pass = pass;
        s_elements = elements;
        s_indices = indices;
        s_at = at;
        s_count = count;
        s_consumed = 0;
    }

    uint32_t Consumed() {
        const uint32_t n = s_consumed;
        s_consumed = 0;
        s_elements = nullptr;
        return n;
    }

    // The fog mode SetupLighting leaves in m_curFogMode.
    decltype(CM2SceneRender::m_curFogMode) FogMode(const CM2SceneRender* r) {
        if ((r->m_curMaterial->m_flags & 2) || r->m_curLighting->m_fogScale <= 0.0f) {
            return CM2SceneRender::FOG_DISABLED;
        }
        return s_fogModes[r->m_curMaterial->m_blendMode];
    }

    // Whether the sun's shadows (WorldShadow.h) leave the piece alone, as SetLocalLighting and SetShadowMapGenericInterior
    // tell it: the mark is one for a draw with all its copies.
    bool Shaded(const CM2SceneRender* r, int32_t localLighting) {
        return !localLighting || (r->m_curLighting->m_flags & 8);
    }

    bool SamePiece(const M2Element* a, const M2Element* b) {
        return b->m_type == M2_ELEMENT_BATCH && b->m_model && b->m_model != a->m_model && b->m_model->m_shared == a->m_model->m_shared &&
               b->m_batch == a->m_batch && b->m_skinSection == a->m_skinSection && b->m_effect == a->m_effect &&
               b->m_vertexPermute == a->m_vertexPermute && b->m_pixelPermute == a->m_pixelPermute && b->m_flags == a->m_flags &&
               !(b->m_model->m_runtimeFlags & M2_FLAGS::M2_CULLED) && (b->m_model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);
    }

    uint32_t Prepare(CM2SceneRender* r) {
        if (!s_elements || s_pass != M2PASS_0 || !g_wxlM2GroupRepeats || !s_vk) {
            return 0;
        }
        const M2Element* first = r->m_curElement;
        if (first != &s_elements[s_indices[s_at]] || (first->m_flags & 4) || r->m_curMaterial->m_blendMode > 1 ||
            r->m_curSkinSection->m_boneCount > 256 || wxl::seam::Listening(WXL_EV_ModelBatchDrawn)) {
            return 0;
        }
        // Is the next element the same piece at all (the common case: no)?
        if (s_at + 1 >= s_count || !SamePiece(first, &s_elements[s_indices[s_at + 1]])) {
            return 0;
        }

        // The state the first piece's setup left: what each copy is worked out from.
        M2Direct::Capture(s_first);
        s_state = s_first;
        Fields kept;
        Save(r, kept);
        uint32_t taken = 0;
        const bool shaded = Shaded(r, r->m_curLocalLighting);

        for (uint32_t j = s_at + 1; j < s_count && taken < kMaxCopies; j++) {
            M2Element* element = &s_elements[s_indices[j]];
            if (!SamePiece(first, element)) {
                break;
            }
            // The draw loop's end for the piece before, its start for this one, DrawBatch's start.
            r->m_prevElement = r->m_curElement;
            r->m_prevType = r->m_curType;
            r->m_prevModel = r->m_curModel;
            r->m_prevShared = r->m_curShared;
            r->m_curLighting = r->m_prevLighting;
            r->m_prevLocalLighting = r->m_curLocalLighting;
            r->m_prevFogMode = r->m_curFogMode;
            r->m_prevBatch = r->m_curBatch;
            r->m_prevSkinSection = r->m_curSkinSection;
            r->m_prevMaterial = r->m_curMaterial;

            r->m_curElement = element;
            r->m_curType = element->m_type;
            r->m_curModel = element->m_model;
            r->m_curShared = element->m_model->m_shared;
            r->m_curLocalLighting = 1;
            r->m_curFogMode = CM2SceneRender::FOG_LIGHTING_COLOR;
            r->m_curLighting = element->m_model->m_currentLighting;
            r->m_data = r->m_curShared->m_data;
            r->m_curBatch = element->m_batch;
            r->m_curSkinSection = element->m_skinSection;
            r->m_curMaterial = &r->m_data->m_materials[r->m_curBatch->m_materialIndex];

            s_try = s_state;
            M2Direct::Lighting(r, s_try);
            M2Direct::Material(r, s_try);
            M2Direct::Textures(r, s_try);
            M2Direct::Shaders(r, s_try);
            r->m_curLocalLighting = s_try.localLighting;
            r->m_curFogMode = FogMode(r);

            // Everything but the vertex registers and the bones must be the first piece's.
            bool same = memcmp(s_try.rs, s_first.rs, sizeof(s_try.rs)) == 0 && memcmp(s_try.ps, s_first.ps, sizeof(s_try.ps)) == 0;
            if (same && s_try.rs[GxRs_ClipPlaneMask] && memcmp(&s_try.clip, &s_first.clip, sizeof(C4Plane)) != 0) {
                same = false;
            }
            if (CShadowCache::s_markCallback && Shaded(r, r->m_curLocalLighting) != shaded) {
                same = false;
            }
            if (!same) {
                break;
            }
            memcpy(s_rows[taken], s_try.vs, sizeof(s_rows[taken]));
            M2PaletteBones(&s_bones[taken * r->m_curSkinSection->m_boneCount], element->m_model, r->m_data, r->m_curSkinSection->m_boneComboIndex, r->m_curSkinSection->m_boneCount);
            s_copies[taken] = element;
            s_copyLocal[taken] = r->m_curLocalLighting;
            s_copyFog[taken] = r->m_curFogMode;
            s_state = s_try;
            taken++;
        }
        Load(r, kept);
        if (!taken) {
            return 0;
        }
        s_vk->draw_repeats(g_theGxDevicePtr, taken, kRows, &s_rows[0][0][0], r->m_curSkinSection->m_boneCount, reinterpret_cast<const float*>(&s_bones[0]));
        return taken;
    }

    void Finish(CM2SceneRender* r, uint32_t prepared) {
        if (!prepared) {
            return;
        }
        const uint32_t done = s_vk->draw_repeats_done(g_theGxDevicePtr);
        wxl::frame::Count("models: pieces drawn as copies", done);
        if (done != prepared) {
            return; // not drawn: the loop draws them itself, one by one, as the original
        }
        const uint32_t last = prepared - 1;
        const M2Direct::State& s = s_state;

        // The device and CShaderEffect as the original's last copy leaves them.
        float* constants = g_theGxDevicePtr->ShaderConstantsLock(GxSh_Vertex);
        memcpy(constants, s.vs, sizeof(s.vs));
        g_theGxDevicePtr->ShaderConstantsUnlock(GxSh_Vertex, 0, kRows);
        CShaderEffect::s_useAlphaRef = s.useAlphaRef;
        CShaderEffect::s_fogColorAlphaRef = s.fogColorAlphaRef;
        CShaderEffect::s_fogParams = s.fogParams;
        CShaderEffect::s_sunDir = s.sunDir;
        CShaderEffect::s_sunAmbient = s.sunAmbient;
        CShaderEffect::s_sunDiffuse = s.sunDiffuse;
        CShaderEffect::s_sunSpec = s.sunSpec;
        CShaderEffect::s_lightEnabled = s.lightEnabled;
        CShaderEffect::s_localLightCount = s.localLightCount;
        CShaderEffect::s_shadowValue = s.shadowValue;
        CShaderEffect::s_localLights = s.localLights;
        const uint32_t bones = r->m_curSkinSection->m_boneCount;
        memcpy(s_paletteBones, &s_bones[last * bones], bones * sizeof(C34Matrix));
        GxBonePaletteSet(s_paletteBones, bones);

        // The renderer's fields name the last copy (the draw loop's end makes it the previous one).
        M2Element* element = s_copies[last];
        r->m_curElement = element;
        r->m_curType = element->m_type;
        r->m_curModel = element->m_model;
        r->m_curShared = element->m_model->m_shared;
        r->m_curLighting = element->m_model->m_currentLighting;
        r->m_data = r->m_curShared->m_data;
        r->m_curBatch = element->m_batch;
        r->m_curSkinSection = element->m_skinSection;
        r->m_curMaterial = &r->m_data->m_materials[r->m_curBatch->m_materialIndex];
        r->m_curLocalLighting = s_copyLocal[last];
        r->m_curFogMode = s_copyFog[last];
        s_consumed = prepared;
    }
}

bool M2RepeatsWanted() {
    g_wxlM2GroupRepeats = M2Repeat::Wanted();
    return g_wxlM2GroupRepeats;
}
#endif
