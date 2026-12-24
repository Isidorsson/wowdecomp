#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <xmmintrin.h>
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Base/ObjectAlloc.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Model2/M2Cache.h"
#include "Engine/Source/Model2/M2InstanceLights.h"
#include "Engine/Source/Model2/M2Physics.h"
#include "Engine/Source/Model2/M2Light.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/Model2/CM2SceneRender.h"
#include "Engine/Source/Services/GfxSingletonManager.h"
#include "Engine/Source/Services/ParticleSystem2.h"
#include "Engine/Source/Services/RibbonEmitter.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"
#include "Engine/Source/ShaderEffect/ShadowCache.h"
#include "Engine/Source/Storm/H/storm.h"
#include "Engine/Source/Tempest/C33Matrix.h"
#include "Engine/Source/Tempest/C3Ray.h"
#include "Engine/Source/Tempest/NTempest.h"
#include "WarcraftXL/Profile.h"
#include <vector>
#include <thread>
#if defined(WOWDECOMP_ARCH_64)
#include "Engine/Source/Model2/M2WorkPool.h"
#include "WarcraftXL/AbSwitch.h"
#endif

// STATIC: 0x00A45374
const uint32_t s_localLighting[M2BLEND_COUNT] = { 1, 1, 1, 1, 1, 0, 0, 1 };

// STATIC: 0x00A453B0
const uint32_t s_blendModes[3][M2BLEND_COUNT] = { { 0, 1, 2, 10, 3, 4, 5, 12 }, { 2, 2, 2, 10, 3, 4, 5, 12 }, { 2, 2, 2, 10, 3, 4, 5, 12 } };

// STATIC: 0x00AF5898
uint32_t CM2Scene::s_optFlags = 0xFFFFFFFF;

// STATIC: 0x00AF58A0
static const float s_lightGridScale = 0.05f;

// STATIC: 0x00D40DA0
static uint32_t s_doodadHash[251];

// VERIFY: abe62346 auto
// OFFSET: 0x0081C990
void CM2Scene::SetTime(uint32_t time) {
    this->m_time = time;
    this->m_cache->UpdateShared();
    this->m_cache->GarbageCollect(0);
}

// VERIFY: fb95d1fc auto
// OFFSET: 0x0081C9C0
void CM2Scene::AdvanceTime(uint32_t delta) {
    WXL_CORE_ZONE("M2.AdvanceTime");
    this->m_time += delta;
    this->m_cache->UpdateShared();
    this->m_cache->GarbageCollect(0);
    this->m_flags |= CM2Scene::SCENE_FLAGS::PROCESSING_CALLBACKS;
    this->m_timeDelta = delta;

    if (delta) {
        CM2Model* model = this->m_animateList;

        while (model) {
            CM2Model* next = model->m_animateNext;
            model->ProcessCallbacksRecursive();
            model = next;
        }
    }

    this->m_flags &= ~CM2Scene::SCENE_FLAGS::PROCESSING_CALLBACKS;
}

// VERIFY: 19239262 auto
// OFFSET: 0x0081CA10
void CM2Scene::SetFloat18(float value) {
    this->m_float18 = value;
}

// VERIFY: a7f69442 manual
// OFFSET: 0x0081CA20
uint32_t ParticleBlendToM2Blend(uint32_t blend) {
    switch (blend) {
        case EGxBlend::GxBlend_AlphaKey:
            return M2BLEND_ALPHA_KEY;
        case EGxBlend::GxBlend_Alpha:
            return M2BLEND_ALPHA;
        case EGxBlend::GxBlend_Add:
            return M2BLEND_ADD;
        case EGxBlend::GxBlend_Mod:
            return M2BLEND_MOD;
        case EGxBlend::GxBlend_Mod2x:
            return M2BLEND_MOD2X;
        case EGxBlend::GxBlend_NoAlphaAdd:
            return M2BLEND_NO_ALPHA_ADD;
        case GxBlend_BlendAdd: // WarcraftXL: M2 blend mode 7
            return M2BLEND_BLEND_ADD;
        default:
            return M2BLEND_OPAQUE;
    }
}

// VERIFY: 26bf08dc manual
// OFFSET: 0x0081CA80
uint32_t ParticleFlagsToM2Flags(uint32_t flags) {
    uint32_t result = M2Material::FLAGS::TWO_SIDED;

    if (!(flags & CParticleMat::FLAGS::LIT)) {
        result = M2Material::FLAGS::UNLIT_TWO_SIDED;
    }

    if (!(flags & CParticleMat::FLAGS::FOGGED)) {
        result |= M2Material::FLAGS::UNFOGGED;
    }

    if (!(flags & CParticleMat::FLAGS::DEPTH_WRITE)) {
        result |= M2Material::FLAGS::NO_DEPTH_WRITE;
    }

    return result;
}

// VERIFY: 500fa91d auto
// OFFSET: 0x0081CAB0
void CM2Scene::PurgeModelCache() {
    if (this->m_cache) {
        this->m_cache->GarbageCollect(1);
    }
}

// VERIFY: e5d07ffa auto
// OFFSET: 0x0081CAC0
void CM2Scene::BeginHitTest() {
    this->m_flags |= CM2Scene::SCENE_FLAGS::HIT_TEST_ACTIVE;
}

// VERIFY: fec263be manual
// OFFSET: 0x0081CAD0
void CM2Scene::AllocateSpaceForHitList() {
    uint32_t count = 0;

    for (CM2Model* model = this->m_hitTestList; model; model = model->m_hitTestNext) {
        count++;
    }

    if (count <= this->m_hitCapacity) {
        return;
    }

    delete[] this->m_hitRecs;
    delete[] this->m_hitOrder;

    if (!this->m_hitCapacity) {
        this->m_hitCapacity = 1;
    }

    while (this->m_hitCapacity < count) {
        this->m_hitCapacity *= 2;
    }

    this->m_hitRecs = new (__FILE__, __LINE__) M2HitRec[this->m_hitCapacity];
    this->m_hitOrder = new (__FILE__, __LINE__) uint32_t[this->m_hitCapacity];
}

// VERIFY: 49f2efe7 manual
// OFFSET: 0x0081CBC0
int32_t CM2Scene::SortHitNear(uint32_t a, uint32_t b, const void* param) {
    const M2HitRec* recs = static_cast<const M2HitRec*>(param);
    const M2HitRec* recA = &recs[a];
    const M2HitRec* recB = &recs[b];

    if (recB->m_interval.m_l > recA->m_interval.m_l) {
        return -1;
    }

    if (recB->m_interval.m_l < recA->m_interval.m_l) {
        return 1;
    }

    if (recB->m_interval.m_h > recA->m_interval.m_h) {
        return -1;
    }

    if (recB->m_interval.m_h < recA->m_interval.m_h) {
        return 1;
    }

    if (b > a) {
        return -1;
    }

    return b < a;
}

// VERIFY: 31f1f896 auto
// OFFSET: 0x0081CC30
void CM2Scene::SetProjectTextureCallback(void (*callback)(const CAaBox&, const CImVector&, int32_t, void*, int32_t), void* param) {
    this->m_projectTextureCallback = callback;
    this->m_projectTextureParam = param;
}

// Not in the original: HashDoodadElement's step, a value's bits mixed in by 19.
static uint32_t MixDoodadHash(uint32_t hash, float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return 19 * hash + bits;
}

static uint32_t MixDoodadHash(uint32_t hash, const C3Vector& value) {
    return MixDoodadHash(MixDoodadHash(MixDoodadHash(hash, value.x), value.y), value.z);
}

// VERIFY: 48d6ecf1 manual
// OFFSET: 0x0081CC50
static uint32_t __stdcall HashDoodadElement(const M2Element* element) {
    const CM2Model* model = element->m_model;
    const CM2Lighting* lighting = model->m_currentLighting;
    uint32_t colorIndex = element->m_batch->m_colorIndex;

    // Not in the original: the fields are read by name. The original read CM2Lighting as 32-bit words at their x86
    // offsets; on x64 those land partly on the diffuse sum, the light distances and the light count, and miss the fog
    // colour, so elements SortDoodad finds equal could hash apart and not form a run.
    uint32_t hash = element->m_index + 19 * static_cast<uint32_t>(reinterpret_cast<uintptr_t>(model->m_shared));
    hash = MixDoodadHash(hash, lighting->m_fogStart);
    hash = MixDoodadHash(hash, lighting->m_fogEnd);
    hash = MixDoodadHash(hash, lighting->m_fogColor);
    hash = MixDoodadHash(hash, lighting->m_sunDiffuse);
    hash = MixDoodadHash(hash, lighting->m_sunAmbient);

    if (colorIndex < model->m_shared->m_data->m_colors.m_count) {
        hash = MixDoodadHash(hash, model->m_colors[colorIndex].m_colorTrack.m_currentValue);
    }

    hash = MixDoodadHash(hash, model->m_diffuseColor);
    hash = MixDoodadHash(hash, model->m_emissiveColor);
    hash = MixDoodadHash(hash, model->unk_01B8);

    // Not in the original: the point lights, which SortDoodad compares too (M2InstanceLights.h).
    return hash + M2InstanceLights::Hash(M2InstanceLights::KeyOf(*lighting));
}

// VERIFY: 3a0615ca auto
// OFFSET: 0x0081CD70
CM2Model* CM2ModelHeap::New() {
    uint32_t handle;
    void* memory = nullptr;

    if (!ObjectAlloc(this->m_heapId, &handle, &memory, false)) {
        return nullptr;
    }

    CM2Model* model = memory ? new (memory) CM2Model() : nullptr;
    model->m_handle = handle;

    return model;
}

// VERIFY: f41c995e auto
// OFFSET: 0x0081CE70
void CM2Scene::AnimateThread(void* param) {
    CM2Scene* scene = static_cast<CM2Scene*>(param);

    for (CM2Model* model = scene->m_animateList; model; model = model->m_animateNext) {
        model = model->m_animateNext;

        if (!model) {
            break;
        }

        if (model->m_attachParent) {
            continue;
        }

        if (model->m_runtimeFlags & M2_FLAGS::M2_STATIC_SINGLE_BONE_OPTIMIZED) {
            model->AnimateMTSimple(&scene->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
        } else {
            model->AnimateMT(&scene->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
        }
    }
}

// VERIFY: 3ba88f51 manual
// OFFSET: 0x0081CF20
int32_t CM2Scene::ComputeRayDirAndLen(const C3Vector& start, const C3Vector& end, float t, float* length, C3Vector* dir) {
    if (t >= 0.0000099999997f) {
        float dx = end.x - start.x;
        float dy = end.y - start.y;
        float dz = end.z - start.z;
        float len = sqrtf(dx * dx + dz * dz + dy * dy);
        *length = len;

        if (len >= 0.0000099999997f) {
            float inv = 1.0f / len;
            dir->x = dx * inv;
            dir->y = dy * inv;
            dir->z = inv * dz;
            return 1;
        }
    }

    for (CM2Model* model = this->m_hitTestList; model; model = model->m_hitTestNext) {
        *model->m_hitTestPrev = nullptr;
        model->m_hitTestPrev = nullptr;
    }

    this->m_flags &= ~CM2Scene::SCENE_FLAGS::HIT_TEST_ACTIVE;

    return 0;
}

// VERIFY: 2e7f6ece manual
// OFFSET: 0x0081CFF0
uint32_t CM2Scene::SphereTestModels(const C3Vector& start, const C3Vector& dir, float length, int32_t frameCheck) {
    uint32_t count = 0;

    for (CM2Model* model = this->m_hitTestList; model; model = model->m_hitTestNext) {
        *model->m_hitTestPrev = nullptr;
        model->m_hitTestPrev = nullptr;

        if (!(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) || model->m_frameStamp == 0xFFFFFFFF) {
            continue;
        }

        if (frameCheck && model->m_frameStamp != this->m_frameStamp) {
            if (model->m_hitTestMode != CM2Model::HIT_TEST_COLLISION || model->m_attachParent) {
                continue;
            }

            model->m_matrixF4 = model->m_worldTransform * this->m_view;
        }

        M2Data* data = model->m_shared->m_data;
        const M2Bounds* bounds = model->m_hitTestMode == CM2Model::HIT_TEST_COLLISION ? &data->m_collisionBounds : &data->m_sequences[model->m_bones->m_sequence.m_sequenceIndex].m_bounds;

        if (fabsf(bounds->m_radius) < 0.00000023841858f) {
            continue;
        }

        const C44Matrix& matrix = model->m_matrixF4;
        C3Vector center((bounds->m_extent.t.x + bounds->m_extent.b.x) * 0.5f, (bounds->m_extent.t.y + bounds->m_extent.b.y) * 0.5f, 0.5f * (bounds->m_extent.t.z + bounds->m_extent.b.z));
        C3Vector position = center * matrix;
        float vx = position.x - start.x;
        float vy = position.y - start.y;
        float vz = position.z - start.z;
        float proj = dir.x * vx + dir.z * vz + dir.y * vy;
        float px = dir.x * proj - vx;
        float py = dir.y * proj - vy;
        float pz = dir.z * proj - vz;
        float radiusSq = bounds->m_radius * ((matrix.a2 * matrix.a2 + matrix.a1 * matrix.a1 + matrix.a0 * matrix.a0) * bounds->m_radius);
        float distSq = px * px + py * py + pz * pz;

        if (distSq > radiusSq) {
            continue;
        }

        float halfSq = radiusSq - distSq;

        if (proj < 0.0f && proj * proj > halfSq) {
            continue;
        }

        float over = proj - length;

        if (over > 0.0f && over * over > halfSq) {
            continue;
        }

        float half = sqrtf(halfSq);
        float tNear = proj - half;

        if ((tNear >= 0.0f ? tNear : 0.0f) > length) {
            tNear = length;
        } else if (tNear < 0.0f) {
            tNear = 0.0f;
        }

        float tFar = proj + half;

        if ((tFar >= 0.0f ? tFar : 0.0f) > length) {
            tFar = length;
        } else if (tFar < 0.0f) {
            tFar = 0.0f;
        }

        M2HitRec* rec = &this->m_hitRecs[count];
        rec->m_interval.m_l = tNear;
        rec->m_model = model;
        rec->m_interval.m_h = tFar;
        rec->m_priority = model->m_hitTestGroup;
        this->m_hitOrder[count] = count;
        count++;
    }

    return count;
}

// VERIFY: d49fadc9 manual
// OFFSET: 0x0081D2C0
void M2BlendBoneMatricesSSE(const C44Matrix* bones, ubyte4 weights, ubyte4 indices, C44Matrix* result) {
    const float* bone = reinterpret_cast<const float*>(&bones[indices.b[0]]);
    __m128 weight = _mm_set1_ps(weights.b[0] * 0.0039215689f);
    __m128 row0 = _mm_mul_ps(_mm_loadu_ps(&bone[0]), weight);
    __m128 row1 = _mm_mul_ps(_mm_loadu_ps(&bone[4]), weight);
    __m128 row2 = _mm_mul_ps(_mm_loadu_ps(&bone[8]), weight);
    __m128 row3 = _mm_mul_ps(_mm_loadu_ps(&bone[12]), weight);

    for (uint32_t i = 1; i < 4; i++) {
        if (!weights.b[i]) {
            break;
        }

        bone = reinterpret_cast<const float*>(&bones[indices.b[i]]);
        weight = _mm_set1_ps(weights.b[i] * 0.0039215689f);
        row0 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(&bone[0]), weight), row0);
        row1 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(&bone[4]), weight), row1);
        row2 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(&bone[8]), weight), row2);
        row3 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(&bone[12]), weight), row3);
    }

    float* out = reinterpret_cast<float*>(result);
    _mm_storeu_ps(&out[0], row0);
    _mm_storeu_ps(&out[4], row1);
    _mm_storeu_ps(&out[8], row2);
    _mm_storeu_ps(&out[12], row3);
    result->a3 = 0.0f;
    result->b3 = 0.0f;
    result->c3 = 0.0f;
    result->d3 = 1.0f;
}

// VERIFY: f7794afd auto
// OFFSET: 0x0081D3D0
void M2BlendBoneMatrices(const C44Matrix* bones, ubyte4 weights, ubyte4 indices, C44Matrix* result) {
    const C44Matrix* bone = &bones[indices.b[0]];
    float weight = weights.b[0] * 0.0039215689f;
    result->a0 = bone->a0 * weight;
    result->a1 = bone->a1 * weight;
    result->a2 = bone->a2 * weight;
    result->b0 = bone->b0 * weight;
    result->b1 = bone->b1 * weight;
    result->b2 = bone->b2 * weight;
    result->c0 = bone->c0 * weight;
    result->c1 = bone->c1 * weight;
    result->c2 = bone->c2 * weight;
    result->d0 = bone->d0 * weight;
    result->d1 = bone->d1 * weight;
    result->d2 = weight * bone->d2;

    for (uint32_t i = 1; i < 4; i++) {
        if (!weights.b[i]) {
            break;
        }

        bone = &bones[indices.b[i]];
        weight = weights.b[i] * 0.0039215689f;
        result->a0 = bone->a0 * weight + result->a0;
        result->a1 = bone->a1 * weight + result->a1;
        result->a2 = bone->a2 * weight + result->a2;
        result->b0 = bone->b0 * weight + result->b0;
        result->b1 = bone->b1 * weight + result->b1;
        result->b2 = bone->b2 * weight + result->b2;
        result->c0 = bone->c0 * weight + result->c0;
        result->c1 = bone->c1 * weight + result->c1;
        result->c2 = bone->c2 * weight + result->c2;
        result->d0 = bone->d0 * weight + result->d0;
        result->d1 = bone->d1 * weight + result->d1;
        result->d2 = weight * bone->d2 + result->d2;
    }
}

// VERIFY: 27fe3564 manual
// OFFSET: 0x0081D510
M2HitRec* CM2Scene::IntersectHitTestTriangles(const uint16_t* indices, const uint16_t* end, uint32_t vertexStart, const C3Vector& start, uint32_t pass, M2HitRec* rec, float& t, M2HitRec* best) {
    for (; indices < end; indices += 3) {
        const C3Vector& v0 = this->m_hitVerts[indices[0] - vertexStart];
        const C3Vector& v1 = this->m_hitVerts[indices[1] - vertexStart];
        const C3Vector& v2 = this->m_hitVerts[indices[2] - vertexStart];
        float det = (v2.y - v0.y) * (v1.x - v0.x) - (v2.x - v0.x) * (v1.y - v0.y);

        if (fabsf(det) < 0.0000099999997f) {
            continue;
        }

        float inv = 1.0f / det;
        float ax = v1.x - start.x;
        float ay = v1.y - start.y;
        float bx = v2.x - start.x;
        float by = v2.y - start.y;
        float w0 = (by * ax - bx * ay) * inv;

        if (w0 < 0.0f) {
            continue;
        }

        float cy = v0.y - start.y;
        float cx = v0.x - start.x;
        float w1 = (bx * cy - by * cx) * inv;

        if (w1 < 0.0f) {
            continue;
        }

        float w2 = inv * (ay * cx - ax * cy);

        if (w2 < 0.0f) {
            continue;
        }

        float z = w1 * v1.z + w2 * v2.z + v0.z * w0;

        if (z >= 0.0f && ((pass && (!best || best->m_priority != rec->m_priority)) || z <= t)) {
            t = z;
            best = rec;
        }
    }

    return best;
}

// VERIFY: 5ae1f294 manual
// OFFSET: 0x0081D680
void CM2Scene::TransformHitTestVerticesBlendSSE(const CM2Model* model, const M2SkinProfile* skinData, const M2SkinSection* section, int32_t normals, const C3Vector& dir, float d) {
    M2Data* data = model->m_shared->m_data;
    C3Vector* out = this->m_hitVerts;
    C44Matrix matrix;
    uint32_t weights = 0;
    uint32_t indices = 0;
    uint32_t end = section->m_vertexStart + section->m_vertexCount;

    for (uint32_t i = section->m_vertexStart; i < end; i++) {
        M2Vertex* vertex = &data->m_vertices[skinData->m_vertices[i]];

        if (*reinterpret_cast<uint32_t*>(&vertex->m_weights) != weights || *reinterpret_cast<uint32_t*>(&vertex->m_indices) != indices) {
            weights = *reinterpret_cast<uint32_t*>(&vertex->m_weights);
            indices = *reinterpret_cast<uint32_t*>(&vertex->m_indices);
            M2BlendBoneMatricesSSE(model->m_boneMatrices, vertex->m_weights, vertex->m_indices, &matrix);
        }

        C3Vector p = vertex->m_position * matrix;

        if (normals) {
            p.x = vertex->m_normal.z * matrix.c0 + vertex->m_normal.y * matrix.b0 + vertex->m_normal.x * matrix.a0 + p.x;
            p.y = vertex->m_normal.z * matrix.c1 + vertex->m_normal.y * matrix.b1 + vertex->m_normal.x * matrix.a1 + p.y;
            p.z = vertex->m_normal.z * matrix.c2 + vertex->m_normal.y * matrix.b2 + vertex->m_normal.x * matrix.a2 + p.z;
        }

        float dist = dir.z * p.z + dir.y * p.y + dir.x * p.x - d;
        out->x = p.x - dir.x * dist;
        out->y = p.y - dir.y * dist;
        out->z = dist;
        out++;
    }
}

// VERIFY: 28c512ee manual
// OFFSET: 0x0081D830
void CM2Scene::TransformHitTestVerticesBlend(const CM2Model* model, const M2SkinProfile* skinData, const M2SkinSection* section, int32_t normals, const C3Vector& dir, float d) {
    M2Data* data = model->m_shared->m_data;
    C3Vector* out = this->m_hitVerts;
    C44Matrix matrix;
    uint32_t weights = 0;
    uint32_t indices = 0;
    uint32_t end = section->m_vertexStart + section->m_vertexCount;

    for (uint32_t i = section->m_vertexStart; i < end; i++) {
        M2Vertex* vertex = &data->m_vertices[skinData->m_vertices[i]];

        if (*reinterpret_cast<uint32_t*>(&vertex->m_weights) != weights || *reinterpret_cast<uint32_t*>(&vertex->m_indices) != indices) {
            weights = *reinterpret_cast<uint32_t*>(&vertex->m_weights);
            indices = *reinterpret_cast<uint32_t*>(&vertex->m_indices);
            M2BlendBoneMatrices(model->m_boneMatrices, vertex->m_weights, vertex->m_indices, &matrix);
        }

        C3Vector p = vertex->m_position * matrix;

        if (normals) {
            p.x = vertex->m_normal.z * matrix.c0 + vertex->m_normal.y * matrix.b0 + vertex->m_normal.x * matrix.a0 + p.x;
            p.y = vertex->m_normal.z * matrix.c1 + vertex->m_normal.y * matrix.b1 + vertex->m_normal.x * matrix.a1 + p.y;
            p.z = vertex->m_normal.z * matrix.c2 + vertex->m_normal.y * matrix.b2 + vertex->m_normal.x * matrix.a2 + p.z;
        }

        float dist = dir.z * p.z + dir.y * p.y + dir.x * p.x - d;
        out->x = p.x - dir.x * dist;
        out->y = p.y - dir.y * dist;
        out->z = dist;
        out++;
    }
}

// VERIFY: e43ce013 manual
// OFFSET: 0x0081D9C0
void CM2Scene::TransformHitTestVertices(const CM2Model* model, const M2SkinProfile* skinData, const M2SkinSection* section, int32_t normals, const C3Vector& dir, float d) {
    M2Data* data = model->m_shared->m_data;
    C3Vector* out = this->m_hitVerts;
    uint32_t end = section->m_vertexStart + section->m_vertexCount;

    for (uint32_t i = section->m_vertexStart; i < end; i++) {
        M2Vertex* vertex = &data->m_vertices[skinData->m_vertices[i]];
        const C44Matrix& matrix = model->m_boneMatrices[vertex->m_indices.b[0]];
        C3Vector p = vertex->m_position * matrix;

        if (normals) {
            p.x = matrix.c0 * vertex->m_normal.z + matrix.b0 * vertex->m_normal.y + vertex->m_normal.x * matrix.a0 + p.x;
            p.y = matrix.c1 * vertex->m_normal.z + matrix.b1 * vertex->m_normal.y + matrix.a1 * vertex->m_normal.x + p.y;
            p.z = matrix.c2 * vertex->m_normal.z + matrix.b2 * vertex->m_normal.y + matrix.a2 * vertex->m_normal.x + p.z;
        }

        float dist = dir.z * p.z + dir.y * p.y + dir.x * p.x - d;
        out->x = p.x - dir.x * dist;
        out->y = p.y - dir.y * dist;
        out->z = dist;
        out++;
    }
}

// VERIFY: d07f8475 manual
// OFFSET: 0x0081DAF0
M2HitRec* CM2Scene::HitTestGeometry(const CM2Model* model, uint32_t pass, const C3Vector& dir, float d, const C3Vector& start, M2HitRec* rec, float& t, M2HitRec* best) {
    M2SkinProfile* skinData = model->m_shared->m_skinData;
    M2Data* data = model->m_shared->m_data;

    for (uint32_t i = 0; i < skinData->m_batches.m_count; i++) {
        M2Batch* batch = &skinData->m_batches[i];

        if (batch->m_materialLayer || (batch->m_flags & M2Batch::FLAGS::NO_HIT_TEST)) {
            continue;
        }

        M2Material* material = &data->m_materials[batch->m_materialIndex];

        if (model->m_hitTestMode == CM2Model::HIT_TEST_NON_OPAQUE && material->m_blendMode == M2BLEND_OPAQUE) {
            continue;
        }

        if (model->m_hitTestMode == CM2Model::HIT_TEST_OPAQUE && material->m_blendMode && !(material->m_flags & M2Material::FLAGS::HIT_TEST_NON_OPAQUE)) {
            continue;
        }

        if (!model->m_skinSections[batch->m_skinSectionIndex]) {
            continue;
        }

        float alpha = model->m_alpha;

        if (batch->m_colorIndex < data->m_colors.m_count) {
            alpha *= model->m_colors[batch->m_colorIndex].m_alphaTrack.m_currentValue;
        }

        if (batch->m_textureCount) {
            alpha *= model->m_textureWeights[data->m_textureWeightCombos[batch->m_textureWeightComboIndex]].m_currentValue;
        }

        if (alpha <= 0.0f) {
            continue;
        }

        M2SkinSection* section = &skinData->m_skinSections[batch->m_skinSectionIndex];

        if (section->m_vertexCount > this->m_hitVertCapacity) {
            delete[] this->m_hitVerts;

            if (!this->m_hitVertCapacity) {
                this->m_hitVertCapacity = 1;
            }

            while (this->m_hitVertCapacity < section->m_vertexCount) {
                this->m_hitVertCapacity *= 2;
            }

            this->m_hitVerts = new (__FILE__, __LINE__) C3Vector[this->m_hitVertCapacity];
        }

        if (section->m_boneInfluences == 1) {
            this->TransformHitTestVertices(model, skinData, section, pass, dir, d);
        } else if (CM2Cache::s_processorFeatures & 4) {
            this->TransformHitTestVerticesBlendSSE(model, skinData, section, pass, dir, d);
        } else {
            this->TransformHitTestVerticesBlend(model, skinData, section, pass, dir, d);
        }

        const uint16_t* indices = &skinData->m_indices[M2SkinSectionIndexStart(*skinData, *section)];
        best = this->IntersectHitTestTriangles(indices, indices + section->m_indexCount, section->m_vertexStart, start, pass, rec, t, best);
    }

    return best;
}

// VERIFY: 4f08e629 manual
// OFFSET: 0x0081DD50
M2HitRec* CM2Scene::HitTestCollision(const CM2Model* model, uint32_t pass, const C3Vector& dir, float d, const C3Vector& start, M2HitRec* rec, float& t, M2HitRec* best) {
    M2Data* data = model->m_shared->m_data;

    if (data->m_collisionPositions.m_count > this->m_hitVertCapacity) {
        delete[] this->m_hitVerts;

        if (!this->m_hitVertCapacity) {
            this->m_hitVertCapacity = 1;
        }

        while (this->m_hitVertCapacity < data->m_collisionPositions.m_count) {
            this->m_hitVertCapacity *= 2;
        }

        this->m_hitVerts = new (__FILE__, __LINE__) C3Vector[this->m_hitVertCapacity];
    }

    for (uint32_t i = 0; i < data->m_collisionPositions.m_count; i++) {
        C3Vector p = data->m_collisionPositions[i] * model->m_matrixF4;
        C3Vector* out = &this->m_hitVerts[i];
        float dist = dir.y * p.y + dir.x * p.x + dir.z * p.z - d;
        out->x = p.x - dir.x * dist;
        out->y = p.y - dir.y * dist;
        out->z = dist;
    }

    const uint16_t* indices = data->m_collisionIndices.Data();

    return this->IntersectHitTestTriangles(indices, indices + data->m_collisionIndices.m_count, 0, start, pass, rec, t, best);
}

// VERIFY: eaeb7d7b manual
// OFFSET: 0x0081DF10
void* CM2Scene::EndHitTest(const C3Vector& start, const C3Vector& end, float& t, int32_t twoPass) {
    C3Vector dir(0.0f, 0.0f, 0.0f);
    float length;

    if (!this->ComputeRayDirAndLen(start, end, t, &length, &dir)) {
        return nullptr;
    }

    this->AllocateSpaceForHitList();

    uint32_t count = this->SphereTestModels(start, dir, length, 1);
    M2HeapSort(&CM2Scene::SortHitNear, this->m_hitOrder, count, this->m_hitRecs);

    M2HitRec* best = nullptr;
    float d = start.z * dir.z + start.y * dir.y + start.x * dir.x;
    float tMax = length;

    if (t < 1.0f) {
        tMax = t * length;
    }

    for (uint32_t pass = 0; ;) {
        for (uint32_t i = 0; i < count; i++) {
            M2HitRec* rec = &this->m_hitRecs[this->m_hitOrder[i]];

            if (pass) {
                if (best && (best->m_priority > rec->m_priority || (best->m_priority == rec->m_priority && tMax <= rec->m_interval.m_l))) {
                    continue;
                }
            } else if (tMax <= rec->m_interval.m_l) {
                break;
            }

            if (rec->m_model->m_hitTestMode == CM2Model::HIT_TEST_COLLISION) {
                best = this->HitTestCollision(rec->m_model, pass, dir, d, start, rec, tMax, best);
            } else {
                best = this->HitTestGeometry(rec->m_model, pass, dir, d, start, rec, tMax, best);
            }
        }

        if (best || !twoPass || ++pass >= 2) {
            break;
        }

        tMax = length;
    }

    this->m_flags &= ~CM2Scene::SCENE_FLAGS::HIT_TEST_ACTIVE;

    if (!best) {
        return nullptr;
    }

    t = tMax / length;

    void* owner = nullptr;

    for (CM2Model* model = best->m_model; model; model = model->m_attachParent) {
        if (model->m_hitTestOwner != reinterpret_cast<void*>(static_cast<intptr_t>(-1))) {
            owner = model->m_hitTestOwner;
            break;
        }
    }

    this->m_lastHit = *best;
    this->m_lastHitOwner = owner;

    return owner;
}

// VERIFY: 9a48c159 manual
// OFFSET: 0x0081E110
void* CM2Scene::EndHitTestCollisionWorld(const C3Vector& start, const C3Vector& end, float& t) {
    C3Vector dir(0.0f, 0.0f, 0.0f);
    float length;

    if (!this->ComputeRayDirAndLen(start, end, t, &length, &dir)) {
        return nullptr;
    }

    this->AllocateSpaceForHitList();

    C3Vector viewStart = start * this->m_view;
    C33Matrix rotation(this->m_view);
    C3Vector viewDir(rotation.a0 * dir.x + rotation.b0 * dir.y + rotation.c0 * dir.z, rotation.c1 * dir.z + rotation.b1 * dir.y + rotation.a1 * dir.x, dir.y * rotation.b2 + dir.z * rotation.c2 + dir.x * rotation.a2);
    float viewLength = sqrtf(this->m_view.a2 * this->m_view.a2 + this->m_view.a1 * this->m_view.a1 + this->m_view.a0 * this->m_view.a0) * length;

    uint32_t count = this->SphereTestModels(viewStart, viewDir, viewLength, 0);
    M2HeapSort(&CM2Scene::SortHitNear, this->m_hitOrder, count, this->m_hitRecs);

    float tMax = length;

    if (t < 1.0f) {
        tMax = length * t;
    }

    M2HitRec* best = nullptr;

    for (uint32_t i = 0; i < count; i++) {
        M2HitRec* rec = &this->m_hitRecs[this->m_hitOrder[i]];

        if (tMax <= rec->m_interval.m_l) {
            break;
        }

        CM2Model* model = rec->m_model;
        M2Data* data = model->m_shared->m_data;

        if (model->m_hitTestMode != CM2Model::HIT_TEST_COLLISION) {
            continue;
        }

        C44Matrix inverse = model->m_worldTransform.Inverse(model->m_worldTransform.Determinant());
        C3Vector localStart = start * inverse;
        C3Vector localEnd = end * inverse;

        C3Ray ray;
        float dx = localEnd.x - localStart.x;
        float dy = localEnd.y - localStart.y;
        float dz = localEnd.z - localStart.z;
        float invLength = 1.0f / sqrtf(dy * dy + dz * dz + dx * dx);
        ray.origin = localStart;
        ray.dir.x = dx * invLength;
        ray.dir.y = dy * invLength;
        ray.dir.z = invLength * dz;

        const uint16_t* indices = data->m_collisionIndices.Data();
        const uint16_t* indicesEnd = indices + data->m_collisionIndices.m_count;

        for (; indices < indicesEnd; indices += 3) {
            float hitT;

            if (NTempest::Intersect(ray, data->m_collisionPositions.Data(), indices, &hitT, nullptr, 0.000001f) && hitT >= 0.0f) {
                float dist = hitT * invLength * length;

                if (tMax >= dist) {
                    tMax = dist;
                    best = rec;
                }
            }
        }
    }

    this->m_flags &= ~CM2Scene::SCENE_FLAGS::HIT_TEST_ACTIVE;

    if (!best) {
        return nullptr;
    }

    t = tMax / length;

    return best->m_model->m_hitTestOwner;
}

// VERIFY: c1963846 manual
// OFFSET: 0x0081E400
void CM2Scene::SelectLights(CM2Lighting* lighting) {
    for (CM2Light* light = this->m_lightList; light; light = light->m_lightNext) {
        lighting->AddLight(light);
    }

    if (!this->m_lightGrid) {
        return;
    }

    const CAaSphere& sphere = lighting->m_sphere4;
    uint32_t maxX = static_cast<int32_t>(floorf((sphere.c.x + sphere.r) * s_lightGridScale + 0.5f)) & 0x3F;
    uint32_t minY = static_cast<int32_t>(floorf((sphere.c.y - sphere.r) * s_lightGridScale - 0.5f)) & 0x3F;
    uint32_t maxY = static_cast<int32_t>(floorf((sphere.r + sphere.c.y) * s_lightGridScale + 0.5f)) & 0x3F;
    uint32_t minX = static_cast<int32_t>(floorf((sphere.c.x - sphere.r) * s_lightGridScale - 0.5f)) & 0x3F;

    for (uint32_t x = minX; ; x = (x + 1) & 0x3F) {
        for (uint32_t y = minY; ; y = (y + 1) & 0x3F) {
            CM2Light* light = this->m_lightGrid[x + 64 * y];

            while (light) {
                CM2Light* next = light->m_lightNext;

                if (!light->m_scene || light->m_stamp == this->m_frameStamp) {
                    lighting->AddLight(light);
                } else {
                    light->SetVisible(0);
                }

                light = next;
            }

            if (y == maxY) {
                break;
            }
        }

        if (x == maxX) {
            break;
        }
    }
}

// VERIFY: b4238a8b auto
// OFFSET: 0x0081E590
void CM2Scene::SetProjectPositionCallback(int32_t (*callback)(const C3Vector&, float&, void*), void* param) {
    this->m_projectPositionCallback = callback;
    this->m_projectPositionParam = param;
    ParticleSystemManager::sm_projectCallback = callback;
    ParticleSystemManager::sm_projectParam = param;
}

// VERIFY: 00778290 manual
// OFFSET: 0x0081E5C0
int32_t CM2Scene::SortDoodad(uint32_t a, uint32_t b, const void* param) {
    const CM2Scene* scene = static_cast<const CM2Scene*>(param);
    const M2Element* elementA = &scene->m_elements.m_data[a];
    const M2Element* elementB = &scene->m_elements.m_data[b];
    const CM2Model* modelA = elementA->m_model;
    const CM2Model* modelB = elementB->m_model;

    if (modelA->m_shared < modelB->m_shared) {
        return -1;
    }

    if (modelA->m_shared > modelB->m_shared) {
        return 1;
    }

    if (static_cast<uint32_t>(elementA->m_index) < static_cast<uint32_t>(elementB->m_index)) {
        return -1;
    }

    if (static_cast<uint32_t>(elementA->m_index) > static_cast<uint32_t>(elementB->m_index)) {
        return 1;
    }

    const CM2Lighting* lightingA = modelA->m_currentLighting;
    const CM2Lighting* lightingB = modelB->m_currentLighting;

    if (lightingA != lightingB) {
        if (lightingB->m_fogStart > lightingA->m_fogStart) {
            return -1;
        }

        if (lightingB->m_fogStart < lightingA->m_fogStart) {
            return 1;
        }

        if (lightingB->m_fogEnd > lightingA->m_fogEnd) {
            return -1;
        }

        if (lightingB->m_fogEnd < lightingA->m_fogEnd) {
            return 1;
        }

        int32_t result = memcmp(&lightingA->m_fogColor, &lightingB->m_fogColor, sizeof(C3Vector));

        if (result < 0) {
            return -1;
        }

        if (result > 0) {
            return 1;
        }

        result = memcmp(&lightingA->m_sunDiffuse, &lightingB->m_sunDiffuse, sizeof(C3Vector));

        if (result < 0) {
            return -1;
        }

        if (result > 0) {
            return 1;
        }

        result = memcmp(&lightingA->m_sunAmbient, &lightingB->m_sunAmbient, sizeof(C3Vector));

        if (result < 0) {
            return -1;
        }

        if (result > 0) {
            return 1;
        }

        // Not in the original: a run is lit once, by its first model's lighting, so its models must share the point
        // lights, sun direction, shadow flags and fog switch as well (M2InstanceLights.h).
        result = M2InstanceLights::Compare(M2InstanceLights::KeyOf(*lightingA), M2InstanceLights::KeyOf(*lightingB));

        if (result) {
            return result;
        }
    }

    uint32_t colorIndex = elementA->m_batch->m_colorIndex;

    if (colorIndex < modelA->m_shared->m_data->m_colors.m_count) {
        int32_t result = memcmp(&modelA->m_colors[colorIndex].m_colorTrack.m_currentValue, &modelB->m_colors[colorIndex].m_colorTrack.m_currentValue, sizeof(C3Vector));

        if (result < 0) {
            return -1;
        }

        if (result > 0) {
            return 1;
        }
    }

    int32_t result = memcmp(&modelA->m_diffuseColor, &modelB->m_diffuseColor, sizeof(C3Vector));

    if (result < 0) {
        return -1;
    }

    if (result > 0) {
        return 1;
    }

    result = memcmp(&modelA->m_emissiveColor, &modelB->m_emissiveColor, sizeof(C3Vector));

    if (result < 0) {
        return -1;
    }

    if (result > 0) {
        return 1;
    }

    if (modelB->unk_01B8 > modelA->unk_01B8) {
        return -1;
    }

    return modelB->unk_01B8 < modelA->unk_01B8;
}

// VERIFY: 3739cccf manual
// OFFSET: 0x0081EA90
int32_t CM2Scene::SortDoodadProxy(uint32_t a, uint32_t b, const void* param) {
    const CM2Scene* scene = static_cast<const CM2Scene*>(param);
    uint32_t keyB = scene->m_elements.m_data[b].m_doodadKey;
    uint32_t keyA = scene->m_elements.m_data[a].m_doodadKey;

    if (keyB > keyA) {
        return -1;
    }

    return keyB < keyA;
}

#if defined(WOWDECOMP_ARCH_64)
// WraithEngine "repeated pieces" (CM2SceneRender.cpp): while on, the solid pieces are ordered by
// piece before creature, so the same piece of many creatures comes together. A creature's own
// pieces keep their order among themselves (every other key is the original's, in its order).
extern bool g_wxlM2GroupRepeats;
bool M2RepeatsWanted();
#endif

// VERIFY: 7a8c9939 manual
// OFFSET: 0x0081EAD0
int32_t CM2Scene::SortOpaqueGeoBatches(M2Element* a, M2Element* b) {
    M2Data* dataA = a->m_model->m_shared->m_data;
    M2Batch* batchA = a->m_batch;
    M2Data* dataB = b->m_model->m_shared->m_data;
    M2Batch* batchB = b->m_batch;

    if (a->m_type == M2_ELEMENT_BATCH) {
        if (batchA->m_materialLayer < batchB->m_materialLayer) {
            return -1;
        }

        if (batchA->m_materialLayer > batchB->m_materialLayer) {
            return 1;
        }

#if defined(WOWDECOMP_ARCH_64)
        // Not in the original: pieces without an effect come first. Compared by model with the others, as below, the order
        // could contradict itself, which the heap sort bears and std::sort does not.
        if (!a->m_effect != !b->m_effect) {
            return a->m_effect ? 1 : -1;
        }
#endif

        if (a->m_effect && b->m_effect) {
            CGxShader* vertexA = a->m_effect->m_vertexShaders[a->m_vertexPermute];
            CGxShader* pixelA = a->m_effect->m_pixelShaders[a->m_pixelPermute];
            CGxShader* vertexB = b->m_effect->m_vertexShaders[b->m_vertexPermute];
            CGxShader* pixelB = b->m_effect->m_pixelShaders[b->m_pixelPermute];

            if (vertexA < vertexB) {
                return -1;
            }

            if (vertexA > vertexB) {
                return 1;
            }

            if (pixelA < pixelB) {
                return -1;
            }

            if (pixelA > pixelB) {
                return 1;
            }
        }

        if (a->m_model->m_shared < b->m_model->m_shared) {
            return -1;
        }

        if (a->m_model->m_shared > b->m_model->m_shared) {
            return 1;
        }

        int32_t optimizedA = a->m_flags & M2Element::FLAGS::OPTIMIZED;
        int32_t optimizedB = b->m_flags & M2Element::FLAGS::OPTIMIZED;

        if (optimizedA < optimizedB) {
            return -1;
        }

        if (optimizedA > optimizedB) {
            return 1;
        }

#if defined(WOWDECOMP_ARCH_64)
        if (!g_wxlM2GroupRepeats) {
#endif
        if (a->m_model < b->m_model) {
            return -1;
        }

        if (a->m_model > b->m_model) {
            return 1;
        }
#if defined(WOWDECOMP_ARCH_64)
        }
#endif

        if (a->m_skinSection->m_boneComboIndex < b->m_skinSection->m_boneComboIndex) {
            return -1;
        }

        if (a->m_skinSection->m_boneComboIndex > b->m_skinSection->m_boneComboIndex) {
            return 1;
        }
    }

    M2Material* materialA = &dataA->m_materials[batchA->m_materialIndex];
    M2Material* materialB = &dataB->m_materials[batchB->m_materialIndex];

    if (materialA->m_blendMode < materialB->m_blendMode) {
        return -1;
    }

    if (materialA->m_blendMode > materialB->m_blendMode) {
        return 1;
    }

    uint32_t flagsA = materialA->m_flags & M2Material::FLAGS::RENDER_STATE_MASK;
    uint32_t flagsB = materialB->m_flags & M2Material::FLAGS::RENDER_STATE_MASK;

    if (flagsA < flagsB) {
        return -1;
    }

    if (flagsA > flagsB) {
        return 1;
    }

    uint16_t count = batchA->m_textureCount < batchB->m_textureCount ? batchA->m_textureCount : batchB->m_textureCount;

    for (uint32_t i = 0; i < count; i++) {
        uint32_t comboA = dataA->m_textureCombos[batchA->m_textureComboIndex + i];
        uint32_t comboB = dataB->m_textureCombos[batchB->m_textureComboIndex + i];
        CTexture* textureA = comboA >= dataA->m_textures.m_count ? nullptr : a->m_model->m_textures[comboA];
        CTexture* textureB = comboB >= dataB->m_textures.m_count ? nullptr : b->m_model->m_textures[comboB];
        intptr_t result = (reinterpret_cast<intptr_t>(textureA) - reinterpret_cast<intptr_t>(textureB)) >> 2;

        if (result < 0) {
            return -1;
        }

        if (result > 0) {
            return 1;
        }
    }

    if (batchA->m_textureCount < batchB->m_textureCount) {
        return -1;
    }

    if (batchA->m_textureCount > batchB->m_textureCount) {
        return 1;
    }

    if (batchB > batchA) {
        return -1;
    }

#if defined(WOWDECOMP_ARCH_64)
    if (g_wxlM2GroupRepeats && a->m_type == M2_ELEMENT_BATCH && batchA == batchB && a->m_model != b->m_model) {
        return a->m_model < b->m_model ? -1 : 1;
    }
#endif
    return batchB < batchA;
}

// VERIFY: 3f02cc62 manual
// OFFSET: 0x0081ED10
int32_t CM2Scene::SortOpaqueRibbons(M2Element* a, M2Element* b) {
    M2Ribbon* ribbonA = &a->m_model->m_shared->m_data->m_ribbons[a->m_index];
    M2Ribbon* ribbonB = &b->m_model->m_shared->m_data->m_ribbons[b->m_index];
    uint32_t count = ribbonA->m_textureIndices.m_count < ribbonB->m_textureIndices.m_count ? ribbonA->m_textureIndices.m_count : ribbonB->m_textureIndices.m_count;

    for (uint32_t i = 0; i < count; i++) {
        CTexture* textureA = a->m_model->m_textures[ribbonA->m_textureIndices[i]];
        CTexture* textureB = b->m_model->m_textures[ribbonB->m_textureIndices[i]];
        intptr_t result = (reinterpret_cast<intptr_t>(textureA) - reinterpret_cast<intptr_t>(textureB)) >> 2;

        if (result < 0) {
            return -1;
        }

        if (result > 0) {
            return 1;
        }
    }

    if (ribbonA->m_textureIndices.m_count < ribbonB->m_textureIndices.m_count) {
        return -1;
    }

    if (ribbonA->m_textureIndices.m_count > ribbonB->m_textureIndices.m_count) {
        return 1;
    }

    if (static_cast<uint32_t>(b->m_index) > static_cast<uint32_t>(a->m_index)) {
        return -1;
    }

    return static_cast<uint32_t>(b->m_index) < static_cast<uint32_t>(a->m_index);
}

// VERIFY: b3646c2c manual
// OFFSET: 0x0081EDF0
int32_t CM2Scene::SortOpaqueParticles(M2Element* a, M2Element* b) {
    CParticleEmitter2* emitterA = a->m_emitter;
    CParticleEmitter2* emitterB = b->m_emitter;
    int32_t blendA = emitterA->m_params.m_material.m_blendMode;
    int32_t blendB = emitterB->m_params.m_material.m_blendMode;

    if (blendA < blendB) {
        return -1;
    }

    if (blendA > blendB) {
        return 1;
    }

    uint32_t flagsA = ParticleFlagsToM2Flags(emitterA->m_params.m_material.m_flags);
    uint32_t flagsB = ParticleFlagsToM2Flags(emitterB->m_params.m_material.m_flags);

    if (flagsA < flagsB) {
        return -1;
    }

    if (flagsA > flagsB) {
        return 1;
    }

    return static_cast<int32_t>((reinterpret_cast<intptr_t>(emitterA->m_texture) - reinterpret_cast<intptr_t>(emitterB->m_texture)) >> 2);
}

// VERIFY: 23fd3c71 auto
// OFFSET: 0x0081EEA0
int32_t CM2Scene::SortOpaque(uint32_t a, uint32_t b, const void* param) {
    const CM2Scene* scene = static_cast<const CM2Scene*>(param);
    M2Element* elementA = &scene->m_elements.m_data[a];
    M2Element* elementB = &scene->m_elements.m_data[b];

    if (elementA->m_type < elementB->m_type) {
        return -1;
    }

    if (elementA->m_type > elementB->m_type) {
        return 1;
    }

    switch (elementA->m_type) {
        case M2_ELEMENT_BATCH:
        case M2_ELEMENT_PROJECTED_BATCH:
            return CM2Scene::SortOpaqueGeoBatches(elementA, elementB);
        case M2_ELEMENT_RIBBON:
            return CM2Scene::SortOpaqueRibbons(elementA, elementB);
        case M2_ELEMENT_PARTICLE:
            return CM2Scene::SortOpaqueParticles(elementA, elementB);
        default:
            return 0;
    }
}

// VERIFY: 962fda53 manual
// OFFSET: 0x0081EF30
int32_t CM2Scene::SortTransparent(uint32_t a, uint32_t b, const void* param) {
    const CM2Scene* scene = static_cast<const CM2Scene*>(param);
    M2Element* elementA = &scene->m_elements.m_data[a];
    M2Element* elementB = &scene->m_elements.m_data[b];

    if (elementB->m_sortDepth < elementA->m_sortDepth) {
        return -1;
    }

    if (elementB->m_sortDepth > elementA->m_sortDepth) {
        return 1;
    }

    uint32_t splitB = elementB->m_flags & M2Element::FLAGS::DEPTH_ONLY;
    uint32_t splitA = elementA->m_flags & M2Element::FLAGS::DEPTH_ONLY;

    if (splitA > splitB) {
        return -1;
    }

    if (splitA < splitB) {
        return 1;
    }

    if (elementA->m_priorityPlane < elementB->m_priorityPlane) {
        return -1;
    }

    if (elementA->m_priorityPlane > elementB->m_priorityPlane) {
        return 1;
    }

    if (elementB->m_depth < elementA->m_depth) {
        return -1;
    }

    if (elementB->m_depth > elementA->m_depth) {
        return 1;
    }

    uint32_t shaderSort = CM2Scene::s_optFlags & CM2Cache::CACHE_FLAGS::CACHE_OPT_SHADER_SORT;

    if (shaderSort && (elementA->m_type != elementB->m_type || elementA->m_model != elementB->m_model) && elementA->m_effect && elementB->m_effect) {
        CGxShader* vertexA = elementA->m_effect->m_vertexShaders[elementA->m_vertexPermute];
        CGxShader* vertexB = elementB->m_effect->m_vertexShaders[elementB->m_vertexPermute];
        CGxShader* pixelA = elementA->m_effect->m_pixelShaders[elementA->m_pixelPermute];
        CGxShader* pixelB = elementB->m_effect->m_pixelShaders[elementB->m_pixelPermute];

        if (vertexA < vertexB) {
            return -1;
        }

        if (vertexA > vertexB) {
            return 1;
        }

        if (pixelA < pixelB) {
            return -1;
        }

        if (pixelA > pixelB) {
            return 1;
        }

        shaderSort = CM2Scene::s_optFlags & CM2Cache::CACHE_FLAGS::CACHE_OPT_SHADER_SORT;
    }

    if (elementA->m_model < elementB->m_model) {
        return -1;
    }

    if (elementA->m_model > elementB->m_model) {
        return 1;
    }

    if (elementA->m_type < elementB->m_type) {
        return -1;
    }

    if (elementA->m_type > elementB->m_type) {
        return 1;
    }

    if (elementA->m_type <= M2_ELEMENT_DOODAD_BATCH) {
        if (elementA->m_batch->m_materialLayer < elementB->m_batch->m_materialLayer) {
            return -1;
        }

        if (elementA->m_batch->m_materialLayer > elementB->m_batch->m_materialLayer) {
            return 1;
        }
    }

    if (!shaderSort || !elementA->m_effect || !elementB->m_effect) {
        return CM2Scene::SortOpaque(a, b, param);
    }

    CGxShader* vertexA = elementA->m_effect->m_vertexShaders[elementA->m_vertexPermute];
    CGxShader* vertexB = elementB->m_effect->m_vertexShaders[elementB->m_vertexPermute];
    CGxShader* pixelA = elementA->m_effect->m_pixelShaders[elementA->m_pixelPermute];
    CGxShader* pixelB = elementB->m_effect->m_pixelShaders[elementB->m_pixelPermute];

    if (vertexA < vertexB) {
        return -1;
    }

    if (vertexA > vertexB) {
        return 1;
    }

    if (pixelA < pixelB) {
        return -1;
    }

    if (pixelA > pixelB) {
        return 1;
    }

    return CM2Scene::SortOpaque(a, b, param);
}

// VERIFY: 706189e1 manual
// OFFSET: 0x0081F0E0
int32_t CM2Scene::SortAdditiveParticles(uint32_t a, uint32_t b, const void* param) {
    const CM2Scene* scene = static_cast<const CM2Scene*>(param);
    M2Element* elementA = &scene->m_elements.m_data[a];
    M2Element* elementB = &scene->m_elements.m_data[b];

    if (elementA->m_sortKey > elementB->m_sortKey) {
        return 1;
    }

    if (elementA->m_sortKey < elementB->m_sortKey) {
        return -1;
    }

    if (elementA->m_type == M2_ELEMENT_PARTICLE || elementB->m_type == M2_ELEMENT_PARTICLE) {
        if (elementA->m_type > elementB->m_type) {
            return -1;
        }

        if (elementA->m_type < elementB->m_type) {
            return 1;
        }
    }

    if (elementA->m_type != M2_ELEMENT_PARTICLE) {
        return CM2Scene::SortTransparent(a, b, param);
    }

    CParticleEmitter2* emitterA = elementA->m_emitter;
    CParticleEmitter2* emitterB = elementB->m_emitter;
    int32_t blendA = emitterA->m_params.m_material.m_blendMode;
    int32_t blendB = emitterB->m_params.m_material.m_blendMode;

    if (blendA < blendB) {
        return -1;
    }

    if (blendA > blendB) {
        return 1;
    }

    uint32_t flagsA = ParticleFlagsToM2Flags(emitterA->m_params.m_material.m_flags);
    uint32_t flagsB = ParticleFlagsToM2Flags(emitterB->m_params.m_material.m_flags);

    if (flagsA < flagsB) {
        return -1;
    }

    if (flagsA > flagsB) {
        return 1;
    }

    return static_cast<int32_t>((reinterpret_cast<intptr_t>(emitterA->m_texture) - reinterpret_cast<intptr_t>(emitterB->m_texture)) >> 2);
}

// VERIFY: 44a0c3d0 manual
// OFFSET: 0x0081F1D0
void __stdcall CM2Scene::ComputeElementShaders(M2Element* element) {
    M2Material* material = &element->m_model->m_shared->m_data->m_materials[element->m_batch->m_materialIndex];
    CM2Lighting* lighting = element->m_model->m_currentLighting;
    uint32_t specular;
    uint32_t lightCount;
    uint32_t shadow;

    if ((material->m_flags & M2Material::FLAGS::UNLIT) || s_localLighting[material->m_blendMode] == (material->m_flags & M2Material::FLAGS::UNLIT)) {
        shadow = 0;
        specular = 0;

        if (material->m_flags & M2Material::FLAGS::UNLIT) {
            lightCount = 0;
        } else {
            lightCount = lighting->m_lightCount;
        }
    } else {
        specular = 1;
        lightCount = lighting->m_lightCount;
        shadow = 0;
    }

    uint32_t boneInfluences = element->m_skinSection->m_boneInfluences;
    int32_t alphaTest;

    // WarcraftXL: blend add (7) adds colour where alpha is 0 too, so it is not alpha-tested
    if (material->m_blendMode == M2BLEND_OPAQUE || material->m_blendMode == M2BLEND_BLEND_ADD) {
        alphaTest = 0;
    } else if (material->m_blendMode == M2BLEND_ALPHA_KEY) {
        alphaTest = static_cast<int32_t>(element->m_alpha * 224.0f);
    } else {
        alphaTest = 1;
    }

    if (!(material->m_flags & M2Material::FLAGS::UNLIT) && (lighting->m_flags & CM2Lighting::SHADOW_MAP_ALLOWED)) {
        if (material->m_flags & M2Material::FLAGS::NO_SHADOW_RECEIVE) {
            shadow = 0;
        } else {
            shadow = CShadowCache::GetShadowValue();

            if (shadow) {
                if (lighting->m_flags & CM2Lighting::INTERIOR) {
                    shadow = 1;
                }

                if (element->m_type == M2_ELEMENT_PROJECTED_BATCH) {
                    shadow = 0;
                }
            }
        }
    }

    int32_t useAlphaTest = alphaTest && (!g_theGxDevicePtr->Caps().m_shaderAlphaRef || shadow);
    uint32_t shadowIndex = shadow > 2 ? 2 : shadow;
    uint32_t boneIndex = boneInfluences > 2 ? 2 : boneInfluences;

    element->m_vertexPermute = specular + 2 * (shadowIndex + boneIndex + 2 * shadowIndex + lightCount + 4 * (shadowIndex + boneIndex + 2 * shadowIndex));
    element->m_shadowValue = shadow;
    element->m_pixelPermute = shadow + 4 * (CShaderEffect::s_usePcfFiltering + 2 * useAlphaTest);
}

// VERIFY: 0712a448 auto
// OFFSET: 0x0081F8C0
void CM2ModelHeap::Delete(CM2Model* model) {
    model->~CM2Model();
    ObjectFree(this->m_heapId, model->m_handle);
}

// VERIFY: 6625d3c0 auto
// OFFSET: 0x0081F8F0
CM2Model* CM2Scene::CreateModel(const char* fileName, uint32_t flags) {
    if (!fileName) {
        return nullptr;
    }

    CM2Shared* shared = this->m_cache->CreateShared(fileName, flags);

    if (!shared) {
        shared = this->m_cache->CreateShared("Spells\\ErrorCube.mdx", 0);
    }

    CM2Model* model = nullptr;

    if (shared) {
        model = g_modelPool->New();

        if (model && !model->Initialize(this, shared, nullptr, flags)) {
            g_modelPool->Delete(model);
            model = nullptr;
        }

        shared->Release();
    }

    return model;
}

// VERIFY: 5dcce774 auto
// OFFSET: 0x0081F970
CM2Model* CM2Scene::DuplicateModel(CM2Model* source, uint32_t flags) {
    if (!source) {
        return nullptr;
    }

    CM2Model* model = g_modelPool->New();

    if (model && !model->Initialize(this, source->m_shared, source, flags)) {
        CM2ModelHeap* heap = g_modelPool;
        model->~CM2Model();
        ObjectFree(heap->m_heapId, model->m_handle);
        return nullptr;
    }

    return model;
}

// VERIFY: 4c9b1c1c manual
// OFFSET: 0x0081F9E0
void CM2Scene::SortAdditiveParticleElements(uint32_t pass) {
    TSGrowableArray<uint32_t>& list = this->m_passElements[pass];
    uint32_t group = 0;
    int32_t prevAdditive = 0;

    for (uint32_t i = 0; i < list.m_count; i++) {
        M2Element* element = &this->m_elements.m_data[list.m_data[i]];
        M2Data* data = element->m_model->m_shared->m_data;
        uint32_t blend = M2BLEND_OPAQUE;

        switch (element->m_type) {
            case M2_ELEMENT_BATCH:
            case M2_ELEMENT_PROJECTED_BATCH:
            case M2_ELEMENT_DOODAD_BATCH:
                blend = data->m_materials[element->m_batch->m_materialIndex].m_blendMode;
                break;
            case M2_ELEMENT_RIBBON:
                blend = data->m_materials[data->m_ribbons[element->m_index].m_materialIndices[0]].m_blendMode;
                break;
            case M2_ELEMENT_PARTICLE:
                blend = (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_FORCE_ADDITIVE_PARTICLE_SORT) ? M2BLEND_ADD : ParticleBlendToM2Blend(element->m_emitter->m_params.m_material.m_blendMode);
                break;
            default:
                break;
        }

        uint32_t gxBlend = s_blendModes[1][blend];
        int32_t additive = gxBlend == 3 || gxBlend == 10;

        if (!additive || !prevAdditive) {
            group++;
        }

        prevAdditive = additive;
        element->m_sortKey = group;
    }

    M2HeapSort(&CM2Scene::SortAdditiveParticles, list.m_data, list.m_count, this);
}

// VERIFY: 3e6be15c manual
// OFFSET: 0x008216C0
CM2Scene::CM2Scene(CM2Cache* cache) {
    this->m_float18 = 0.0f;
    this->m_refCount = 1;
    this->m_cache = cache;
    this->m_modelList = nullptr;
    this->m_time = 0;
    this->m_frameStamp = 0;
    this->m_flags = CM2Scene::SCENE_FLAGS::NONE;
    this->m_lightList = nullptr;
    this->m_lightGrid = nullptr;
    this->m_animateList = nullptr;
    this->m_drawList = nullptr;
    this->m_particleList = nullptr;
    this->m_projectTextureCallback = nullptr;
    this->m_projectPositionCallback = nullptr;
    this->m_hitTestList = nullptr;
    this->m_hitRecs = nullptr;
    this->m_hitOrder = nullptr;
    this->m_hitCapacity = 0;
    this->m_hitVerts = nullptr;
    this->m_hitVertCapacity = 0;
    this->m_liquidTypeId = 0;
    CM2Scene::s_optFlags = 0;
    this->m_passMask = 0xFFFFFFFF;
}

// VERIFY: aa195899 manual
// OFFSET: 0x00821850
CM2Scene::~CM2Scene() {
    for (CM2Model* model = this->m_modelList; model; model = this->m_modelList) {
        while (model->Release()) {
        }
    }

    delete[] this->m_lightGrid;
    delete[] this->m_hitRecs;
    delete[] this->m_hitOrder;
    delete[] this->m_hitVerts;
}

// VERIFY: 7bb79c57 manual
// OFFSET: 0x00821930
M2Element* CM2Scene::AddParticleElement(CParticleEmitter2* emitter, CM2Model* model, float depth, float alpha, int32_t split, uint32_t& index, uint32_t& additiveCount) {
    if (!emitter->HasLiveParticles() || emitter->m_params.m_particleType == CParticleEmitter2::PARTICLE_TYPE::PT_MODEL) {
        return nullptr;
    }

    M2Element* element = this->m_elements.New();

    if (!element) {
        return nullptr;
    }

    element->m_alpha = alpha;
    element->m_model = model;
    element->m_type = M2_ELEMENT_PARTICLE;
    element->m_flags = M2Element::FLAGS::NONE;
    element->m_emitter = emitter;
    element->m_priorityPlane = emitter->m_priorityPlane;
    element->m_sortDepth = model->m_scaleSq;
    element->m_effect = nullptr;
    element->m_depth = depth;
    element->m_vertexPermute = 0xFFFFFFFF;
    element->m_pixelPermute = 0xFFFFFFFF;
    element->m_shadowValue = 0;

    int32_t blend = emitter->m_params.m_material.m_blendMode;

    if (blend == 10 || blend == 3) {
        additiveCount++;
    }

    if (blend > 1 || alpha < 0.99998999f) {
        TSGrowableArray<uint32_t>* list = (!split || (emitter->m_flags & CParticleEmitter2::RUNTIME_FLAGS::PROJECT)) ? &this->m_passElements[2] : &this->m_passElements[1];
        list->New(index);
    } else {
        this->m_passElements[0].New(index);
    }

    index++;

    return element;
}

// The pieces (elements) one model adds to the draw lists. The original does this inline in
// CM2Scene::Animate; it is the same code, written once for two kinds of destination: the scene's own
// lists (as the original), or a helper thread's private lists that are joined afterwards in order.
template <class Sink>
static bool M2AddModelElements(CM2Scene* scene, CM2Model* model, Sink& sink, uint32_t& elementIndex) {
    CM2Lighting* lighting = model->m_currentLighting;
    M2Data* data = model->m_shared->m_data;
    int32_t above = lighting->m_flags & CM2Lighting::ABOVE_LIQUID;
    int32_t below = lighting->m_flags & CM2Lighting::BELOW_LIQUID;

    if (above && below) {
        C3Vector center((data->m_bounds.m_extent.b.x + data->m_bounds.m_extent.t.x) * 0.5f, (data->m_bounds.m_extent.t.y + data->m_bounds.m_extent.b.y) * 0.5f, 0.5f * (data->m_bounds.m_extent.t.z + data->m_bounds.m_extent.b.z));
        const C44Matrix& matrix = model->m_matrixF4;
        float radius = sqrtf(matrix.a2 * matrix.a2 + matrix.a1 * matrix.a1 + matrix.a0 * matrix.a0) * data->m_bounds.m_radius;
        C3Vector position = center * matrix;
        const C4Plane& plane = lighting->m_liquidPlane;
        float dist = plane.n.y * position.y + plane.n.z * position.z + position.x * plane.n.x + plane.d;

        above = 1;

        if (-radius > dist) {
            above = 0;
        }

        below = radius >= dist;

        if (!(scene->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_CLIP_PLANES) && above && radius >= dist) {
            below = scene->m_liquidTypeId != 0;
            above = scene->m_liquidTypeId == 0;
        }
    }

    M2ModelOptGeo* optGeo = model->m_optGeo;
    M2SkinProfile* skinData = model->m_shared->m_skinData;
    int32_t optimized = optGeo != nullptr;
    int32_t depthSort = (scene->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_Z_FILL) && !(model->m_creationFlags & CM2Model::INSTANCE_FLAGS::INSTANCE_DISABLE_DEPTH_SORT_AND_CHILD_INHERITANCE) && (model->m_runtimeFlags & M2_FLAGS::M2_DEPTH_SORT_ALLOWED);
    uint32_t batchCount = optGeo ? optGeo->m_batchCount : skinData->m_batches.m_count;

    for (uint32_t i = 0; i < batchCount; i++) {
        M2Batch* batch;
        M2SkinSection* section;

        if (optimized) {
            batch = &optGeo->m_batches[i];
            section = &optGeo->m_skinSections[batch->m_skinSectionIndex];
        } else {
            batch = &skinData->m_batches[i];
            section = &model->m_shared->m_skinSections[batch->m_skinSectionIndex];

            if (!model->m_skinSections[batch->m_skinSectionIndex]) {
                continue;
            }
        }

        if (batch->m_shader == M2Batch::SHADER_ID::SPECIAL_COMBINED) {
            continue;
        }

        float alpha = model->m_alpha;

        if (batch->m_colorIndex < data->m_colors.m_count) {
            alpha *= model->m_colors[batch->m_colorIndex].m_alphaTrack.m_currentValue;
        }

        if (batch->m_textureCount) {
            alpha *= model->m_textureWeights[data->m_textureWeightCombos[batch->m_textureWeightComboIndex]].m_currentValue;
        }

        if (alpha < 0.000099999997f) {
            continue;
        }

        M2Material* material = &data->m_materials[batch->m_materialIndex];
        BOOL projected = (batch->m_flags & M2Batch::FLAGS::PROJECTED_TEXTURE) && scene->m_projectTextureCallback;
        M2Material* baseMaterial = batch->m_materialLayer ? &data->m_materials[batch->m_materialIndex - batch->m_materialLayer] : material;
        int32_t transparent = baseMaterial->m_blendMode > M2BLEND_ALPHA_KEY || alpha < 0.99998999f;
        CShaderEffect* effect = optimized ? model->m_optGeo->m_effects[i] : model->m_shared->m_effects[i];

        if (!effect) {
            continue;
        }

        M2Element* element = sink.NewElement();

        if (!element) {
            return false;
        }

        if (projected) {
            element->m_type = M2_ELEMENT_PROJECTED_BATCH;
        } else if (!model->IsBatchDoodadCompatible(batch) || transparent) {
            element->m_type = M2_ELEMENT_BATCH;
        } else {
            element->m_type = M2_ELEMENT_DOODAD_BATCH;
        }

        element->m_model = model;
        element->m_flags = M2Element::FLAGS::NONE;

        if (transparent == 1 && above && below && !projected) {
            element->m_flags = M2Element::FLAGS::LIQUID_CLIP;
        }

        if (optimized) {
            element->m_flags |= M2Element::FLAGS::OPTIMIZED;
        }

        element->m_alpha = alpha;
        element->m_index = i;
        element->m_priorityPlane = batch->m_priorityPlane;
        element->m_batch = batch;
        element->m_skinSection = section;
        element->m_effect = effect;
        CM2Scene::ComputeElementShaders(element);

        float sortDepth;

        if (transparent < 1) {
            element->m_depth = model->m_scaleSq;
            sortDepth = model->m_scaleSq;
        } else if (data->m_flags & M2Data::FLAGS::SORT_BY_DISTANCE) {
            C3Vector position = section->m_sortCenterPosition * model->m_boneMatrices[section->m_centerBoneIndex];
            element->m_depth = position.z * position.z + position.y * position.y + position.x * position.x;
            sortDepth = model->m_scaleSq;
        } else {
            const C44Matrix& bone = model->m_boneMatrices[section->m_centerBoneIndex];
            float depth;

            if (batch->m_flags & M2Batch::FLAGS::SURFACE_SORT_MASK) {
                C3Vector position = section->m_sortCenterPosition * bone;
                C3Vector normal = position;
                float lengthSq = position.x * position.x + position.z * position.z + position.y * position.y;

                if (lengthSq > 0.00000023841858f) {
                    float inv = 1.0f / sqrtf(lengthSq);
                    normal.x = position.x * inv;
                    normal.y = inv * position.y;
                    normal.z = inv * position.z;
                }

                float radius = sqrtf(bone.a2 * bone.a2 + bone.a1 * bone.a1 + bone.a0 * bone.a0) * section->m_sortRadius;

                if (batch->m_flags & M2Batch::FLAGS::SORT_NEAR_SURFACE) {
                    position.x = position.x - normal.x * radius;
                    position.y = position.y - normal.y * radius;
                    position.z = position.z - normal.z * radius;
                } else {
                    position.x = normal.x * radius + position.x;
                    position.y = normal.y * radius + position.y;
                    position.z = normal.z * radius + position.z;
                }

                depth = position.y * position.y + position.x * position.x + position.z * position.z;

                if (position.z < 0.0f) {
                    depth = -depth;
                }
            } else {
                C3Vector position = section->m_sortCenterPosition * bone;
                depth = position.z * position.z + position.y * position.y + position.x * position.x;
            }

            element->m_depth = depth;

            if (!depthSort || projected || (material->m_flags & M2Material::FLAGS::NO_DEPTH_WRITE)) {
                sortDepth = element->m_depth;
            } else {
                sortDepth = model->m_scaleSq;
            }
        }

        element->m_sortDepth = sortDepth;

        if (element->m_type == M2_ELEMENT_DOODAD_BATCH) {
            sink.Doodad(elementIndex);
        } else if (transparent == 1) {
            if (projected) {
                if (!below) {
                    sink.Pass(1, elementIndex);
                } else {
                    sink.Pass(2, elementIndex);
                }
            } else {
                if (above) {
                    sink.Pass(1, elementIndex);
                }

                if (below) {
                    sink.Pass(2, elementIndex);
                }
            }
        } else {
            sink.Pass(transparent, elementIndex);
        }

        elementIndex++;

        if (depthSort && !projected && transparent >= 1 && !(material->m_flags & M2Material::FLAGS::NO_DEPTH_WRITE)) {
            element->m_depth = FLT_MAX;

            M2Element* copy = sink.NewElement();

            if (!copy) {
                return false;
            }

            *copy = sink.ElementAt(elementIndex - 1);
            copy->m_flags |= M2Element::FLAGS::DEPTH_ONLY;

            if (above) {
                sink.Pass(1, elementIndex);
            }

            if (below) {
                sink.Pass(2, elementIndex);
            }

            elementIndex++;
        }
    }

    for (uint32_t i = 0; i < data->m_ribbons.m_count; i++) {
        if (model->m_ribbonEmitters[i]->IsDead()) {
            continue;
        }

        float alpha = model->m_effectiveAlpha;
        M2Ribbon* ribbon = &data->m_ribbons[i];

        if (ribbon->m_alphaTrack.m_sequenceTimes.m_count) {
            alpha *= model->m_ribbons[i].m_alphaTrack.m_currentValue;
        }

        M2Material* material = &data->m_materials[ribbon->m_materialIndices[0]];
        M2Element* element = sink.NewElement();

        if (!element) {
            continue;
        }

        element->m_alpha = alpha;
        element->m_index = i;
        element->m_type = M2_ELEMENT_RIBBON;
        element->m_model = model;
        element->m_flags = M2Element::FLAGS::NONE;
        element->m_priorityPlane = ribbon->m_priorityPlane;
        element->m_sortDepth = model->m_scaleSq;
        element->m_effect = nullptr;
        element->m_depth = model->m_scaleSq;
        element->m_vertexPermute = 0xFFFFFFFF;
        element->m_pixelPermute = 0xFFFFFFFF;
        element->m_shadowValue = 0;

        if (material->m_blendMode > M2BLEND_ALPHA_KEY || alpha < 0.99998999f) {
            if (above) {
                sink.Pass(1, elementIndex);
            } else {
                sink.Pass(2, elementIndex);
            }
        } else {
            sink.Pass(0, elementIndex);
        }

        elementIndex++;
    }

    if (model->m_drawCallback) {
        M2Element* element = sink.NewElement();

        if (element) {
            element->m_type = M2_ELEMENT_CALLBACK;
            element->m_alpha = 1.0f;
            element->m_model = model;
            element->m_flags = M2Element::FLAGS::NONE;
            element->m_index = 0;
            element->m_priorityPlane = 0;
            element->m_sortDepth = model->m_scaleSq;
            element->m_effect = nullptr;
            element->m_depth = model->m_scaleSq;
            element->m_vertexPermute = 0xFFFFFFFF;
            element->m_pixelPermute = 0xFFFFFFFF;
            element->m_shadowValue = 0;

            if (model->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_20) {
                sink.Pass(0, elementIndex);
            } else if (above) {
                sink.Pass(1, elementIndex);
            } else {
                sink.Pass(2, elementIndex);
            }

            elementIndex++;
        }
    }

    return true;
}

namespace {
    // Writes straight into the scene's lists, exactly as the original.
    struct M2SceneSink {
        CM2Scene* scene;
        M2Element* NewElement() { return scene->m_elements.New(); }
        M2Element& ElementAt(uint32_t index) { return scene->m_elements.m_data[index]; }
        void Doodad(uint32_t index) { scene->m_doodadElements.New(index); }
        void Pass(uint32_t pass, uint32_t index) { scene->m_passElements[pass].New(index); }
    };
}

#if defined(WOWDECOMP_ARCH_64)
// Not in the original (x64 only): with hundreds of models in view, building their pieces is a
// noticeable part of the main thread's frame. The models are split into runs; helper threads build
// each run's pieces into private lists (numbered from 0), and the main thread then appends the runs
// one after another, renumbering, so the scene's lists come out exactly as the original builds them.
// Follows WXL_ANIM_FINISH_THREADS (on); WXL_DRAWLIST_THREADS=0 turns it off alone.
namespace {
    struct M2LocalSink {
        std::vector<M2Element> elements;
        std::vector<uint32_t> doodads;
        std::vector<uint32_t> passes[3];
        uint32_t first = 0; // first model of this run
        uint32_t end = 0;   // one past its last model
        bool ok = true;

        void Clear() {
            elements.clear();
            doodads.clear();
            for (auto& pass : passes) {
                pass.clear();
            }
            ok = true;
        }
        M2Element* NewElement() { elements.emplace_back(); return &elements.back(); }
        M2Element& ElementAt(uint32_t index) { return elements[index]; }
        void Doodad(uint32_t index) { doodads.push_back(index); }
        void Pass(uint32_t pass, uint32_t index) { passes[pass].push_back(index); }
    };

    struct M2DrawListJob {
        CM2Scene* scene;
        CM2Model* const* models;
        M2LocalSink* sinks;
    };

    std::vector<CM2Model*> s_drawListModels;
    std::vector<M2LocalSink> s_drawListSinks;

    // Stage A (WraithEngine): the end of the animation (building the list of model pieces, sorting
    // it) on the helper threads when many models are in view. WXL_ANIM_FINISH_THREADS=0 turns it
    // off (the original, all on the main thread).
    bool M2AnimFinishThreadsEnabled() {
        // (Stage A was measured with the in-game switch; it now follows only its launcher switch,
        // so wxlAB tests the newest change alone.)
        static int s_enabled = -1;
        if (s_enabled < 0) {
            char value[8];
            size_t got = 0;
            s_enabled = !(getenv_s(&got, value, sizeof(value), "WXL_ANIM_FINISH_THREADS") == 0 && got > 0 && value[0] == '0');
        }
        return s_enabled != 0;
    }

    // WXL_FAST_SORT=0: the original's heap sort for the solid pieces and the doodad copies too.
    bool M2FastSortEnabled() {
        static const bool s_enabled = [] {
            char value[8];
            size_t got = 0;
            return !(getenv_s(&got, value, sizeof(value), "WXL_FAST_SORT") == 0 && got > 0 && value[0] == '0');
        }();
        return s_enabled;
    }

    // Fewer models than this: the list is built on the main thread as the original does (measured
    // 2026-12-06: with few models handing the work out costs about what it saves).
    constexpr uint32_t kDrawListThreadedModels = 48;
    // Fewer pieces than this: the three passes are sorted one after another on the main thread.
    constexpr uint32_t kSortThreadedPieces = 256;

    bool M2DrawListThreadsEnabled() {
        static int s_enabled = -1;
        if (s_enabled < 0) {
            char value[8];
            size_t got = 0;
            // WXL_DRAWLIST_THREADS=1/0 forces it; otherwise it follows WXL_ANIM_FINISH_THREADS.
            if (getenv_s(&got, value, sizeof(value), "WXL_DRAWLIST_THREADS") == 0 && got > 0) {
                s_enabled = value[0] == '1';
            } else {
                s_enabled = 2; // follows M2AnimFinishThreadsEnabled, which can change in game
            }
        }
        return s_enabled == 2 ? M2AnimFinishThreadsEnabled() : s_enabled != 0;
    }

    void M2DrawListRun(uint32_t index, void* context) {
        M2DrawListJob* job = static_cast<M2DrawListJob*>(context);
        M2LocalSink& sink = job->sinks[index];
        sink.Clear();
        uint32_t elementIndex = 0;
        for (uint32_t i = sink.first; i < sink.end; i++) {
            if (!M2AddModelElements(job->scene, job->models[i], sink, elementIndex)) {
                sink.ok = false;
                return;
            }
        }
    }
}
#endif

// VERIFY: d0feeb6c manual
// OFFSET: 0x00821A20
int32_t CM2Scene::Animate(const C3Vector& cameraPos) {
    WXL_CORE_ZONE("M2.Animate");
    this->AnimatePrepare(cameraPos);
    {
        // Timed parts of the animation, so Logs/FrameStutter.log shows which of them the main thread spends on.
        WXL_CORE_ZONE("Anim.Bones"); // the bone poses, spread over the animation threads
        this->AnimateBones();
    }
    return this->AnimateRest();
}

#if defined(WOWDECOMP_ARCH_64)
// Not in the original (x64 only): the bone poses started on the helper threads, so the main thread
// can draw the ground meanwhile (AnimateKick), and the rest of Animate once they are done
// (AnimateFinish). The models, their order and each one's floating point state are the original's:
// the first, third... model with the main thread's state, the second, fourth... with a fresh
// thread's, as the client's own animation thread had. WXL_ANIM_OVERLAP=0 turns it off.
namespace {
    struct AnimOverlapJob {
        std::vector<CM2Model*> models;
        uint32_t               split   = 0;
        uint32_t               mainCsr = 0;
        uint32_t               freshCsr = 0;
        CM2Scene*              scene   = nullptr;
        bool                   kicked  = false;
    };
    AnimOverlapJob s_animOverlap;

    uint32_t FreshThreadCsr() {
        static uint32_t s_csr = 0;
        static bool     s_read = false;
        if (!s_read) {
            std::thread([] { s_csr = _mm_getcsr(); }).join();
            s_read = true;
        }
        return s_csr;
    }

    void AnimOverlapRun(uint32_t index, void* context) {
        AnimOverlapJob& job   = *static_cast<AnimOverlapJob*>(context);
        CM2Model*       model = job.models[index];
        const uint32_t  own   = _mm_getcsr();
        _mm_setcsr(index < job.split ? job.mainCsr : job.freshCsr);
        if (model->m_runtimeFlags & M2_FLAGS::M2_STATIC_SINGLE_BONE_OPTIMIZED) {
            model->AnimateMTSimple(&job.scene->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
        } else {
            model->AnimateMT(&job.scene->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
        }
        _mm_setcsr(own);
    }
}

bool CM2Scene::AnimateOverlapEnabled() {
    static int s_enabled = -1;
    if (s_enabled < 0) {
        char   value[8];
        size_t got = 0;
        s_enabled = !(getenv_s(&got, value, sizeof(value), "WXL_ANIM_OVERLAP") == 0 && got > 0 && value[0] == '0');
    }
    return s_enabled != 0;
}

bool CM2Scene::AnimateKick(const C3Vector& cameraPos) {
    AnimOverlapJob& job = s_animOverlap;
    M2WorkPool::Pool* pool = M2WorkPool::Get();
    if (job.kicked || !pool || !(this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS) || !CM2Scene::AnimateOverlapEnabled()) {
        return false;
    }
    WXL_CORE_ZONE("Anim.Kick");
    this->AnimatePrepare(cameraPos);

    // The client's own split: the main thread the first, third... model, its worker the second,
    // fourth...; a model attached to another is its parent's to animate.
    job.models.clear();
    for (CM2Model* model = this->m_animateList; model; model = model->m_animateNext) {
        if (!model->m_attachParent) {
            job.models.push_back(model);
        }
        model = model->m_animateNext;
        if (!model) {
            break;
        }
    }
    job.split = static_cast<uint32_t>(job.models.size());
    for (CM2Model* model = this->m_animateList; model; model = model->m_animateNext) {
        model = model->m_animateNext;
        if (!model) {
            break;
        }
        if (!model->m_attachParent) {
            job.models.push_back(model);
        }
    }
    job.mainCsr  = _mm_getcsr();
    job.freshCsr = FreshThreadCsr();
    job.scene    = this;
    if (job.models.empty()) {
        job.kicked = true; // nothing to wait for; AnimateFinish still runs the rest
        return true;
    }
    if (!pool->Kick(static_cast<uint32_t>(job.models.size()), &AnimOverlapRun, &job)) {
        // A batch is out already: the poses now, here, as the original did.
        for (uint32_t k = 0; k < job.models.size(); k++) {
            AnimOverlapRun(k, &job);
        }
    } else {
        job.kicked = true;
        return true;
    }
    job.kicked = true;
    job.models.clear();
    return true;
}

int32_t CM2Scene::AnimateFinish() {
    WXL_CORE_ZONE("M2.Animate");
    AnimOverlapJob& job = s_animOverlap;
    if (job.kicked) {
        WXL_CORE_ZONE("Anim.Bones"); // here only the wait for what the helpers have not finished
        if (!job.models.empty()) {
            const uint32_t own = _mm_getcsr();
            M2WorkPool::Get()->Join();
            _mm_setcsr(own);
            wxl::frame::Count("helper pool: model poses the main thread did itself %", 100.0 * M2WorkPool::Get()->CallerJobs() / job.models.size());
        }
        job.kicked = false;
        job.models.clear();
    }
    return this->AnimateRest();
}
#endif

void CM2Scene::AnimatePrepare(const C3Vector& cameraPos) {
    this->m_frameStamp++;
    M2Physics::SceneAnimated(this);

    uint32_t optFlags = this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER3_MASK;

    if (CM2Scene::s_optFlags != optFlags) {
        CM2Scene::s_optFlags = optFlags;
    }

    CGxMatrixStack& viewStack = g_theGxDevicePtr->m_xforms[GxXform_View];
    this->m_view = viewStack.m_mtx[viewStack.m_level];
    C3Vector move(-cameraPos.x, -cameraPos.y, -cameraPos.z);
    this->m_view.Translate(move);
    this->m_viewInv = this->m_view.Inverse(this->m_view.Determinant());
}

void CM2Scene::AnimateBones() {
    if (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS) {
        this->m_cache->BeginThread(&CM2Scene::AnimateThread, this);

        for (CM2Model* model = this->m_animateList; model; ) {
            if (!model->m_attachParent) {
                if (model->m_runtimeFlags & M2_FLAGS::M2_STATIC_SINGLE_BONE_OPTIMIZED) {
                    model->AnimateMTSimple(&this->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
                } else {
                    model->AnimateMT(&this->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
                }
            }

            CM2Model* next = model->m_animateNext;

            if (!next) {
                break;
            }

            model = next->m_animateNext;
        }

        this->m_cache->WaitThread();
    } else {
        for (CM2Model* model = this->m_animateList; model; model = model->m_animateNext) {
            if (model->m_attachParent) {
                continue;
            }

            if (model->m_runtimeFlags & M2_FLAGS::M2_STATIC_SINGLE_BONE_OPTIMIZED) {
                model->AnimateMTSimple(&this->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
            } else {
                model->AnimateMT(&this->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
            }
        }
    }
}

int32_t CM2Scene::AnimateRest() {
    {
    WXL_CORE_ZONE("Anim.MainThreadPart"); // the part of each model's animation the client keeps on the main thread
#if defined(WOWDECOMP_ARCH_64)
    M2ParticleMoveBegin();
#endif
    for (CM2Model* model = this->m_animateList; model; model = model->m_animateNext) {
        if (!model->m_attachParent) {
            model->AnimateST();
        }
    }
#if defined(WOWDECOMP_ARCH_64)
    M2ParticleMoveFinish();
#endif
    }

    {
    WXL_CORE_ZONE("Anim.Lighting");
    while (this->m_animateList) {
        CM2Model* model = this->m_animateList;
        this->m_animateList = model->m_animateNext;
        model->m_animatePrev = nullptr;
        model->m_animateNext = nullptr;
        model->SetupLighting();
    }
    }

    this->m_doodadElements.m_count = 0;

    for (uint32_t i = 0; i < 3; i++) {
        this->m_passElements[i].m_count = 0;
    }

    this->m_elements.m_count = 0;

    uint32_t elementIndex = 0;

    WXL_CORE_ZONE_VAR(listZone, "Anim.DrawList"); // the list of model pieces to draw, then sorted (to the end)
#if defined(WOWDECOMP_ARCH_64)
    if (M2DrawListThreadsEnabled() && M2WorkPool::Get()) {
        // Same unlinking and checks as the original, on the main thread (the drawable check may
        // finish setting a model up); the pieces are then built on the helper threads.
        M2LitDoodadBatching(); // settles its one-time setting here, not on a helper thread
        s_drawListModels.clear();
        while (this->m_drawList) {
            CM2Model* model = this->m_drawList;
            this->m_drawList = model->m_drawNext;
            model->m_runtimeFlags &= ~M2_FLAGS::M2_DRAW_AND_PARTICLES_MASK;
            model->m_drawPrev = nullptr;
            model->m_drawNext = nullptr;

            if (!model->IsDrawable(0, 0) || (model->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_4000)) {
                continue;
            }

#ifdef WOWDECOMP_DEBUG_FEATURES
            // Debug feature: model bounds and collision displays, queued here on the main thread (see the loop below).
            model->DebugDraw(this->m_viewInv);
#endif

            s_drawListModels.push_back(model);
        }

        const uint32_t modelCount = static_cast<uint32_t>(s_drawListModels.size());
        if (modelCount < kDrawListThreadedModels) {
            // Few models: built here, straight into the scene's lists, exactly as the original.
            M2SceneSink sceneSink = { this };
            for (CM2Model* model : s_drawListModels) {
                if (!M2AddModelElements(this, model, sceneSink, elementIndex)) {
                    return 0;
                }
            }
            s_drawListModels.clear();
        }
        const uint32_t runSize = 24;
        const uint32_t runCount = modelCount < kDrawListThreadedModels ? 0 : (modelCount + runSize - 1) / runSize;
        if (s_drawListSinks.size() < runCount) {
            s_drawListSinks.resize(runCount);
        }
        for (uint32_t r = 0; r < runCount; r++) {
            s_drawListSinks[r].first = r * runSize;
            s_drawListSinks[r].end = (r + 1) * runSize < modelCount ? (r + 1) * runSize : modelCount;
        }

        M2DrawListJob job = { this, s_drawListModels.data(), s_drawListSinks.data() };
        if (runCount > 1) {
            M2WorkPool::Get()->Run(runCount, &M2DrawListRun, &job);
        } else if (runCount == 1) {
            M2DrawListRun(0, &job);
        }

        for (uint32_t r = 0; r < runCount; r++) {
            M2LocalSink& sink = s_drawListSinks[r];
            const uint32_t base = elementIndex;
            if (!sink.elements.empty()) {
                this->m_elements.Add(static_cast<uint32_t>(sink.elements.size()), sink.elements.data());
            }
            for (uint32_t index : sink.doodads) {
                this->m_doodadElements.New(base + index);
            }
            for (uint32_t pass = 0; pass < 3; pass++) {
                for (uint32_t index : sink.passes[pass]) {
                    this->m_passElements[pass].New(base + index);
                }
            }
            elementIndex += static_cast<uint32_t>(sink.elements.size());
            if (!sink.ok) {
                return 0;
            }
        }
    } else
#endif
    {
    M2SceneSink sceneSink = { this };
    while (this->m_drawList) {
        CM2Model* model = this->m_drawList;
        this->m_drawList = model->m_drawNext;
        model->m_runtimeFlags &= ~M2_FLAGS::M2_DRAW_AND_PARTICLES_MASK;
        model->m_drawPrev = nullptr;
        model->m_drawNext = nullptr;

        if (!model->IsDrawable(0, 0) || (model->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_4000)) {
            continue;
        }

#ifdef WOWDECOMP_DEBUG_FEATURES
        // Debug feature: model bounds and collision displays (CM2Model::ShowBoundingSphere / ShowBoundingBox /
        // ShowCollision / ShowCollisionAaBox), queued once per frame for each model that draws.
        model->DebugDraw(this->m_viewInv);
#endif

        if (!M2AddModelElements(this, model, sceneSink, elementIndex)) {
            return 0;
        }
    }
    }

    uint32_t additiveCount = 0;

    while (this->m_particleList) {
        CM2Model* model = this->m_particleList;
        this->m_particleList = model->m_particleNext;
        model->m_particlePrev = nullptr;
        model->m_particleNext = nullptr;

        if (!model->IsDrawable(0, 0)) {
            continue;
        }

        CM2Lighting* lighting = model->m_currentLighting;
        M2Data* data = model->m_shared->m_data;
        int32_t split = lighting->m_flags & CM2Lighting::ABOVE_LIQUID;

        if ((lighting->m_flags & CM2Lighting::ABOVE_LIQUID) && (lighting->m_flags & CM2Lighting::BELOW_LIQUID)) {
            C3Vector center((data->m_bounds.m_extent.t.x + data->m_bounds.m_extent.b.x) * 0.5f, (data->m_bounds.m_extent.t.y + data->m_bounds.m_extent.b.y) * 0.5f, 0.5f * (data->m_bounds.m_extent.t.z + data->m_bounds.m_extent.b.z));
            const C44Matrix& matrix = model->m_matrixF4;
            float radius = sqrtf(matrix.a2 * matrix.a2 + matrix.a1 * matrix.a1 + matrix.a0 * matrix.a0) * data->m_bounds.m_radius;
            C3Vector position = center * matrix;
            const C4Plane& plane = lighting->m_liquidPlane;
            split = -radius <= plane.n.y * position.y + plane.n.z * position.z + plane.n.x * position.x + plane.d;
        }

        for (uint32_t i = 0; i < data->m_particles.m_count; i++) {
            CParticleEmitter2* emitter = model->m_particleEmitters[i];

            if ((model->m_runtimeFlags & M2_FLAGS::M2_CULLED) && (emitter->m_flags & CParticleEmitter2::RUNTIME_FLAGS::LOCAL_SPACE)) {
                continue;
            }

            if (emitter->m_flags & CParticleEmitter2::RUNTIME_FLAGS::UNKNOWN_02000000) {
                continue;
            }

            if (!model->m_particles[i].m_active) {
                continue;
            }

            float alpha = model->m_effectiveAlpha;

            if (alpha < 0.000099999997f) {
                continue;
            }

            M2Particle* particle = &data->m_particles[i];
            C3Vector position = particle->m_position * model->m_boneMatrices[particle->m_boneIndex];
            float depth = position.z * position.z + position.y * position.y + position.x * position.x;

            this->AddParticleElement(emitter, model, depth, alpha, split, elementIndex, additiveCount);

            for (uint32_t j = 0; j < emitter->m_childEmitterCount; j++) {
                this->AddParticleElement(emitter->m_childEmitters[j], model, depth, alpha, split, elementIndex, additiveCount);
            }
        }
    }

    WXL_CORE_ZONE_VAR(sortZone, "Anim.Sort"); // grouping and sorting the pieces (to the end)
#if defined(WOWDECOMP_ARCH_64)
    M2RepeatsWanted(); // whether the same piece of many creatures is to come together this frame
#endif
    uint32_t doodadCount = this->m_doodadElements.m_count;

    if (doodadCount > 1) {
        memset(s_doodadHash, 0xFF, sizeof(s_doodadHash));

        for (uint32_t i = 0; i < doodadCount; i++) {
            uint32_t index = this->m_doodadElements.m_data[i];
            M2Element* element = &this->m_elements.m_data[index];
            uint32_t start = HashDoodadElement(element) % (sizeof(s_doodadHash) / sizeof(s_doodadHash[0]));
            uint32_t slot = start;

            while (true) {
                if (++slot >= sizeof(s_doodadHash) / sizeof(s_doodadHash[0])) {
                    slot = 0;
                }

                uint32_t other = s_doodadHash[slot];

                if (other == 0xFFFFFFFF || slot == start) {
                    s_doodadHash[slot] = index;
                    break;
                }

                if (!CM2Scene::SortDoodad(index, other, this)) {
                    break;
                }
            }

            this->m_elements.m_data[index].m_doodadKey = s_doodadHash[slot];
        }
    }

#if defined(WOWDECOMP_ARCH_64)
    // Not in the original: a faster sort. Copies sharing a key are twins drawn together, so their order
    // among themselves does not matter; the result is grouped exactly as the heap sort groups it.
    if (!M2FastSortEnabled()) {
        M2HeapSort(&CM2Scene::SortDoodadProxy, this->m_doodadElements.m_data, doodadCount, this);
    } else {
        const M2Element* elements = this->m_elements.m_data;
        std::sort(this->m_doodadElements.m_data, this->m_doodadElements.m_data + doodadCount, [elements](uint32_t a, uint32_t b) {
            return elements[a].m_doodadKey < elements[b].m_doodadKey;
        });
    }
#else
    M2HeapSort(&CM2Scene::SortDoodadProxy, this->m_doodadElements.m_data, doodadCount, this);
#endif

    uint32_t out = 0;

    for (uint32_t i = 0; i < doodadCount; ) {
        uint32_t index = this->m_doodadElements.m_data[i];
        this->m_doodadElements.m_data[out++] = index;

        uint32_t j = i + 1;

        if (j < doodadCount) {
            uint32_t key = this->m_elements.m_data[index].m_doodadKey;

            do {
                uint32_t other = this->m_doodadElements.m_data[j];

                if (key != this->m_elements.m_data[other].m_doodadKey) {
                    break;
                }

                this->m_doodadElements.m_data[out++] = other;
                j++;
            } while (j < doodadCount);
        }

        if (j - i <= 1) {
#if WXL_FRAME_ENABLED
            wxl::frame::Count("doodad copies with no twin", 1.0);
#endif
            this->m_elements.m_data[index].m_type = M2_ELEMENT_BATCH;
            CM2Scene::ComputeElementShaders(&this->m_elements.m_data[index]);
            this->m_passElements[0].New(index);
            out--;
            i++;
        } else {
            this->m_elements.m_data[index].m_count = j - i;
#if WXL_FRAME_ENABLED
            wxl::frame::Count("doodad draws, copies together", 1.0);
            wxl::frame::Count("doodad copies drawn together", static_cast<double>(j - i));
            const CM2Lighting* groupLighting = this->m_elements.m_data[index].m_model->m_currentLighting;
            if (groupLighting && groupLighting->m_lightCount) {
                wxl::frame::Count("  of them lit by nearby lights", static_cast<double>(j - i));
            }
#endif
            i = j;
        }
    }

    this->m_doodadElements.SetCount(out);

#if defined(WOWDECOMP_ARCH_64)
    // Not in the original: a faster sort. std::sort needs a comparison that never contradicts itself, so
    // particles compare their texture addresses whole (SortOpaqueParticles cuts the difference to 32 bits,
    // which on x64 can flip its sign), and pieces that compare equal keep their list order.
    // Stage A: the three passes are separate lists and the comparisons only read the pieces, so with
    // many pieces they are sorted at the same time on the helper threads (each with the main thread's
    // floating point state). The result is the same as sorting them one after another.
    struct PassSortJob {
        CM2Scene* scene;
        uint32_t  csr;
    };
    auto sortPass = [](uint32_t pass, void* context) {
        PassSortJob& job = *static_cast<PassSortJob*>(context);
        CM2Scene* scene = job.scene;
        const uint32_t own = _mm_getcsr();
        _mm_setcsr(job.csr);
        if (pass == 0 && !M2FastSortEnabled()) {
            M2HeapSort(&CM2Scene::SortOpaque, scene->m_passElements[0].m_data, scene->m_passElements[0].m_count, scene);
        } else if (pass == 0) {
        {
            const M2Element* elements = scene->m_elements.m_data;
            std::sort(scene->m_passElements[0].m_data, scene->m_passElements[0].m_data + scene->m_passElements[0].m_count, [scene, elements](uint32_t a, uint32_t b) {
                int32_t result;
                const M2Element& ea = elements[a];
                const M2Element& eb = elements[b];

                if (ea.m_type == M2_ELEMENT_PARTICLE && eb.m_type == M2_ELEMENT_PARTICLE) {
                    const CParticleEmitter2* pa = ea.m_emitter;
                    const CParticleEmitter2* pb = eb.m_emitter;
                    result = (pa->m_params.m_material.m_blendMode > pb->m_params.m_material.m_blendMode) - (pa->m_params.m_material.m_blendMode < pb->m_params.m_material.m_blendMode);

                    if (!result) {
                        uint32_t fa = ParticleFlagsToM2Flags(pa->m_params.m_material.m_flags);
                        uint32_t fb = ParticleFlagsToM2Flags(pb->m_params.m_material.m_flags);
                        result = (fa > fb) - (fa < fb);
                    }

                    if (!result) {
                        result = (pa->m_texture > pb->m_texture) - (pa->m_texture < pb->m_texture);
                    }
                } else {
                    result = CM2Scene::SortOpaque(a, b, scene);
                }

                return result ? result < 0 : a < b;
            });
        }
        } else {
            M2HeapSort(&CM2Scene::SortTransparent, scene->m_passElements[pass].m_data, scene->m_passElements[pass].m_count, scene);
        }
        _mm_setcsr(own);
    };
    {
        PassSortJob sortJob = { this, _mm_getcsr() };
        const uint32_t pieces = this->m_passElements[0].m_count + this->m_passElements[1].m_count + this->m_passElements[2].m_count;
        if (M2AnimFinishThreadsEnabled() && M2WorkPool::Get() && pieces >= kSortThreadedPieces) {
            M2WorkPool::Get()->Run(3, sortPass, &sortJob);
        } else {
            for (uint32_t pass = 0; pass < 3; pass++) {
                sortPass(pass, &sortJob);
            }
        }
    }
#else
    M2HeapSort(&CM2Scene::SortOpaque, this->m_passElements[0].m_data, this->m_passElements[0].m_count, this);
    M2HeapSort(&CM2Scene::SortTransparent, this->m_passElements[1].m_data, this->m_passElements[1].m_count, this);
    M2HeapSort(&CM2Scene::SortTransparent, this->m_passElements[2].m_data, this->m_passElements[2].m_count, this);
#endif

#if WXL_FRAME_ENABLED
    // Stage A, measurement only: how many solid model pieces repeat another one's model piece this
    // frame (same model file, same piece), which is what drawing copies together could merge.
    // Counted on the frames that time the hot sections (one in eight), times eight.
    if (::wxl::frame::S().hot) {
        static std::vector<std::pair<const void*, const void*>> s_pieceKeys;
        s_pieceKeys.clear();
        for (uint32_t i = 0; i < this->m_passElements[0].m_count; i++) {
            const M2Element& element = this->m_elements.m_data[this->m_passElements[0].m_data[i]];
            if (element.m_type == M2_ELEMENT_BATCH && element.m_model) {
                s_pieceKeys.emplace_back(element.m_model->m_shared, element.m_batch);
            }
        }
        std::sort(s_pieceKeys.begin(), s_pieceKeys.end());
        const size_t distinct = static_cast<size_t>(std::unique(s_pieceKeys.begin(), s_pieceKeys.end()) - s_pieceKeys.begin());
        wxl::frame::Count("models: solid pieces", 8.0 * static_cast<double>(s_pieceKeys.size()));
        wxl::frame::Count("models: solid pieces repeating another", 8.0 * static_cast<double>(s_pieceKeys.size() - distinct));
        wxl::frame::Count("models: see-through pieces", 8.0 * static_cast<double>(this->m_passElements[1].m_count + this->m_passElements[2].m_count));
    }
#endif

    if ((this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES) && additiveCount > 1) {
        this->SortAdditiveParticleElements(1);
        this->SortAdditiveParticleElements(2);
    }

    return 1;
}

// VERIFY: 651a4228 auto
// OFFSET: 0x00823040
void CM2Scene::Release() {
    if (this->m_refCount-- == 1) {
        delete this;
    }
}

// VERIFY: 610b7e45 manual
// OFFSET: 0x00823CB0
void CM2Scene::Draw(M2PASS pass) {
    WXL_CORE_ZONE("M2.Draw");
    if (!((1 << pass) & this->m_passMask)) {
        return;
    }

    DebugLog("Model2 Pass %d", pass);

    uint32_t optFlags = this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER3_MASK;

    if (CM2Scene::s_optFlags != optFlags) {
        CM2Scene::s_optFlags = optFlags;
    }

    CM2SceneRender render(this);
    render.Draw(pass, this->m_elements.m_data, this->m_passElements[pass].m_data, this->m_passElements[pass].m_count);

    if (pass == M2PASS_0) {
        render.Draw(M2PASS_0, this->m_elements.m_data, this->m_doodadElements.m_data, this->m_doodadElements.m_count);
    }
}
