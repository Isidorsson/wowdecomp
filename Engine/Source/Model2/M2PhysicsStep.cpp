// SPDX-License-Identifier: GPL-3.0-or-later
// Model physics (M2Physics.h): bodies simulated in AnimateMT, their bones written back, the minute's line. Ported from
// wxl-modern-m2 physics/PhysicsStep.cpp (dev d63e6d52) onto the decomp's model types.

#include "Engine/Source/Model2/M2PhysicsDetail.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Model2/M2Data.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Scene.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/Model2/M2Wind.h"
#include "Engine/Source/Tempest/C44Matrix.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>

namespace M2Physics {

using namespace Detail;

namespace {

constexpr float REBASE_DISTANCE = 32.0f; // yards from the simulation's origin before it moves to the model
constexpr uint32_t FORGET_FRAMES = 600;  // a model's state kept this long unsimulated
constexpr float MAX_WIND_FRAME = 0.25f;  // seconds: a longer frame steps the wind this far

// A model's simulation.
struct ModelState {
    const CM2Shared* shared = nullptr;
    const CM2Scene* scene = nullptr;
    const CM2Model* parent = nullptr;
    uint32_t attachment = 0;
    const Rig* rig = nullptr;
    uint32_t lastTime = 0;
    uint32_t seen = 0;     // s_frame when last simulated
    double origin[3] = {}; // the simulation's space: the world's, from here
    State state;
    std::vector<Pose> animated;
    bool primed = false;
};

std::mutex s_stateLock;
std::unordered_map<const CM2Model*, std::unique_ptr<ModelState>> s_states;
uint32_t s_frame = 0;
const CM2Scene* s_worldScene = nullptr;
std::chrono::steady_clock::time_point s_lastFrame = std::chrono::steady_clock::now();

// The minute's numbers.
std::atomic<uint64_t> s_models { 0 }, s_bodies { 0 }, s_steps { 0 }, s_ns { 0 }, s_resets { 0 }, s_frames { 0 }, s_maxNs { 0 };
std::atomic<uint64_t> s_solverNs { 0 }, s_far { 0 }, s_over { 0 }, s_contacts { 0 }, s_legModels { 0 }, s_windModels { 0 }, s_windMilli { 0 };
std::atomic<int32_t> s_frameModels { 0 }; // models simulated this frame (maxModels)
std::chrono::steady_clock::time_point s_lastLine = std::chrono::steady_clock::now();
std::atomic<bool> s_toldRoundTrip { false };

void Prime(ModelState& m, const CM2Model* model, const Rig* rig) {
    m.shared = model->m_shared;
    m.scene = model->m_scene;
    m.parent = model->m_attachParent;
    m.attachment = model->m_attachmentIndex;
    m.rig = rig;
    m.primed = false;
}

// Once per rig: its bodies' places against its bones' pivots. Near 0 when the rig fits its model; a wrong fit, a bone
// renumbered by the converter or a pivot moved shows here.
void CheckPivots(Rig& rig, const M2Data* data) {
    if (rig.checked.exchange(true)) {
        return;
    }
    float worst = 0.0f;
    uint16_t worstBone = 0;
    for (const Body& body : rig.prepared.bodies) {
        const C3Vector& pivot = data->m_bones[body.bone].m_pivot;
        float dx = body.rest.x - pivot.x;
        float dy = body.rest.y - pivot.y;
        float dz = body.rest.z - pivot.z;
        float apart = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (apart > worst) {
            worst = apart;
            worstBone = body.bone;
        }
    }
    Blizzard::Log::Printf(1, LOG_FILE, "physics: %s: bodies against their bones' pivots: %g yd apart at most (bone %u)\n", rig.file.c_str(), worst, worstBone);
}

// The wearer's legs (the model it is attached to, animated before it), in the simulation's space: a capsule between
// two kept pivots, as thick as legRadius of the leg's length.
void WearerLegs(const CM2Model* model, const ModelState& m, const Affine& viewInv, std::vector<Obstacle>& obstacles) {
    const CM2Model* wearer = model->m_attachParent;
    if (!g_params.collisions || g_config.legRadius <= 0.0f || !wearer || wearer->m_scene != model->m_scene || !wearer->m_boneMatrices
        || !wearer->m_shared || !wearer->m_shared->m_data) {
        return;
    }

    const Legs* legs = LegsOf(wearer->m_shared);
    const M2Data* data = wearer->m_shared->m_data;
    uint32_t wearerBones = data->m_bones.m_count;
    thread_local std::vector<V3> points;
    for (const auto& chain : legs->chains) {
        points.clear();
        for (uint16_t b : chain) {
            if (b >= wearerBones) {
                break;
            }
            const C3Vector& pivot = data->m_bones[b].m_pivot;
            const float at[3] = { pivot.x, pivot.y, pivot.z };
            V3 world = Point(at, Then(FromMatrix(wearer->m_boneMatrices[b]), viewInv));
            points.push_back({ static_cast<float>(double(world.x) - m.origin[0]), static_cast<float>(double(world.y) - m.origin[1]),
                static_cast<float>(double(world.z) - m.origin[2]) });
        }
        float length = 0.0f;
        for (size_t k = 1; k < points.size(); k++) {
            float dx = points[k].x - points[k - 1].x;
            float dy = points[k].y - points[k - 1].y;
            float dz = points[k].z - points[k - 1].z;
            length += std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        for (size_t k = 1; k < points.size(); k++) {
            obstacles.push_back({ points[k - 1], points[k], g_config.legRadius * length });
        }
    }
    if (!obstacles.empty()) {
        s_legModels.fetch_add(1, std::memory_order_relaxed);
    }
}

// The wind at the model, for the world's scene alone (a frame's or a glue screen's space is not the world's).
bool WindAt(const CM2Model* model, const ModelState& m, V3& air) {
    if (g_params.airDensity <= 0.0f || !s_worldScene || model->m_scene != s_worldScene) {
        return false;
    }
    float v[3];
    const V3 o = m.animated[0].origin;
    if (!M2Wind::At(m.origin[0] + o.x, m.origin[1] + o.y, m.origin[2] + o.z, v)) {
        return false;
    }
    air = { v[0], v[1], v[2] };
    s_windModels.fetch_add(1, std::memory_order_relaxed);
    s_windMilli.fetch_add(static_cast<uint64_t>(std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) * 1000.0f), std::memory_order_relaxed);
    return true;
}

// The space follows the model: past REBASE_DISTANCE from its origin, the origin moves to it (the bodies with it).
void Rebase(ModelState& m) {
    const V3 o = m.animated[0].origin;
    if (o.x * o.x + o.y * o.y + o.z * o.z <= REBASE_DISTANCE * REBASE_DISTANCE) {
        return;
    }
    auto move = [&o](V3& v) { v = { v.x - o.x, v.y - o.y, v.z - o.z }; };
    m.origin[0] += o.x;
    m.origin[1] += o.y;
    m.origin[2] += o.z;
    for (BodyState& b : m.state.bodies) {
        move(b.x);
        move(b.xPrev);
    }
    for (Pose& l : m.state.last) {
        move(l.origin);
    }
    for (Obstacle& l : m.state.obstacles) {
        move(l.a);
        move(l.b);
    }
    for (Pose& a : m.animated) {
        move(a.origin);
    }
}

// The moving bodies' bones written back, their descendants carried along (a billboard keeps its turn).
void WriteBones(CM2Model* model, const ModelState& m, const Rig& rig, const Affine& view, bool reset) {
    const Prepared& p = rig.prepared;
    const M2Data* data = model->m_shared->m_data;
    uint32_t boneCount = data->m_bones.m_count;
    thread_local std::vector<Affine> deltas;
    thread_local std::vector<uint8_t> moved;
    deltas.resize(boneCount);
    moved.assign(boneCount, 0);
    for (size_t i = 0; i < p.bodies.size(); i++) {
        const Body& b = p.bodies[i];
        if (!b.dynamic) {
            continue;
        }
        C44Matrix& matrix = model->m_boneMatrices[b.bone];
        const Affine before = FromMatrix(matrix);
        const Affine after = ViewFromPose(PoseOf(p, m.state, static_cast<uint32_t>(i), m.animated.data()), b.rest, m.origin, view);
        // The first start: a body still at its animated pose must give its bone's matrix back (told once).
        if (reset && !s_toldRoundTrip.exchange(true)) {
            float worst = 0.0f;
            for (int32_t k = 0; k < 9; k++) {
                worst = std::max(worst, std::fabs(after.m[k] - before.m[k]));
            }
            for (int32_t k = 0; k < 3; k++) {
                worst = std::max(worst, std::fabs(after.t[k] - before.t[k]));
            }
            Blizzard::Log::Printf(1, LOG_FILE, "physics: %s: bone %u through the world and back at its start: %g at most apart (view space, yards)\n",
                rig.file.c_str(), b.bone, worst);
        }
        Affine inverse;
        if (!Inverse(before, inverse)) {
            continue;
        }
        deltas[b.bone] = Then(inverse, after);
        moved[b.bone] = 2; // a body's own
        ToMatrix(after, matrix);
    }

    for (uint32_t i = 0; i < boneCount; i++) {
        const M2CompBone& bone = data->m_bones[i];
        uint16_t parent = bone.m_parentIndex;
        if (moved[i] || parent >= boneCount || !moved[parent]) {
            continue;
        }
        C44Matrix& matrix = model->m_boneMatrices[i];
        const Affine before = FromMatrix(matrix);
        const Affine& d = deltas[parent];
        Affine after = Then(before, d);
        if (bone.m_flags & M2CompBone::FLAGS::BILLBOARD_MASK) {
            // A billboard: its turn kept (it faces the eye), its pivot carried.
            const float pivot[3] = { bone.m_pivot.x, bone.m_pivot.y, bone.m_pivot.z };
            const V3 was = Point(pivot, before);
            const float wasAt[3] = { was.x, was.y, was.z };
            const V3 now = Point(wasAt, d);
            after = before;
            after.t[0] += now.x - was.x;
            after.t[1] += now.y - was.y;
            after.t[2] += now.z - was.z;
        }
        deltas[i] = d;
        moved[i] = 1;
        ToMatrix(after, matrix);
    }
}

void Count(uint64_t ns, uint32_t steps, bool reset, const Prepared& p) {
    s_models.fetch_add(1, std::memory_order_relaxed);
    s_bodies.fetch_add(p.dynamicBodies, std::memory_order_relaxed);
    s_steps.fetch_add(steps, std::memory_order_relaxed);
    s_ns.fetch_add(ns, std::memory_order_relaxed);
    // The slowest model of the minute, with its steps and whether it started again (ns * 512 + steps * 2 + start).
    uint64_t packed = ns * 512 + std::min<uint64_t>(steps, 255) * 2 + (reset ? 1 : 0);
    uint64_t prev = s_maxNs.load(std::memory_order_relaxed);
    while (packed > prev && !s_maxNs.compare_exchange_weak(prev, packed, std::memory_order_relaxed)) {
    }
}

void TellMinute() {
    auto now = std::chrono::steady_clock::now();
    if (now - s_lastLine < std::chrono::seconds(60)) {
        return;
    }
    s_lastLine = now;
    uint64_t frames = std::max<uint64_t>(s_frames.exchange(0), 1);
    uint64_t models = s_models.exchange(0);
    uint64_t bodies = s_bodies.exchange(0);
    uint64_t steps = s_steps.exchange(0);
    uint64_t ns = s_ns.exchange(0);
    uint64_t resets = s_resets.exchange(0);
    uint64_t maxPacked = s_maxNs.exchange(0);
    uint64_t solverNs = s_solverNs.exchange(0);
    uint64_t contacts = s_contacts.exchange(0);
    uint64_t legModels = s_legModels.exchange(0);
    uint64_t windModels = s_windModels.exchange(0);
    uint64_t windMilli = s_windMilli.exchange(0);
    uint64_t distant = s_far.exchange(0);
    uint64_t over = s_over.exchange(0);
    size_t rigs;
    size_t states;
    {
        std::shared_lock lock(g_rigLock);
        rigs = g_rigs.size();
    }
    {
        std::lock_guard lock(s_stateLock);
        states = s_states.size();
    }
    if (!models && !rigs) {
        return;
    }
    double perFrame = 1.0 / static_cast<double>(frames);
    Blizzard::Log::Printf(1, LOG_FILE,
        "physics: a minute of %llu frames: %.1f models simulated a frame (%.1f moving bodies, %.1f steps), %.2f us a frame (%.2f us a "
        "model, %.2f of it in the solver; at most %.1f us, %llu steps%s), %llu restarts; %.1f a frame left to their animation for "
        "distance, %.1f past the frame's budget; %.1f contacts a frame, %.1f models a frame kept off their wearer's legs; %.1f "
        "models a frame in the wind (%.1f yd/s on average); %zu shared models with a rig, %zu model states (%s)\n",
        static_cast<unsigned long long>(frames), models * perFrame, bodies * perFrame, steps * perFrame, ns / 1000.0 * perFrame,
        models ? ns / 1000.0 / models : 0.0, models ? solverNs / 1000.0 / models : 0.0, (maxPacked / 512) / 1000.0,
        static_cast<unsigned long long>((maxPacked / 2) & 255), (maxPacked & 1) ? ", a start" : "", static_cast<unsigned long long>(resets),
        distant * perFrame, over * perFrame, contacts * perFrame, legModels * perFrame, windModels * perFrame,
        windModels ? windMilli / 1000.0 / windModels : 0.0, rigs, states, On() ? "on" : "off");
}

// Once a frame on the main thread, outside the animation phase: the wind's step, the states of models gone, the
// minute's line.
void Frame() {
    auto now = std::chrono::steady_clock::now();
    float dt = std::min(std::chrono::duration<float>(now - s_lastFrame).count(), MAX_WIND_FRAME);
    s_lastFrame = now;
    M2Wind::Frame(dt);

    s_frame++;
    s_frames.fetch_add(1, std::memory_order_relaxed);
    if ((s_frame & 255) == 0) {
        std::lock_guard lock(s_stateLock);
        for (auto it = s_states.begin(); it != s_states.end();) {
            it = s_frame - it->second->seen > FORGET_FRAMES ? s_states.erase(it) : std::next(it);
        }
    }
    TellMinute();
}

}

void Animate(CM2Model* model) {
    if (!On() || !model || !model->m_shared || !model->m_scene || !model->m_boneMatrices) {
        return;
    }
    Rig* rig = RigOf(model->m_shared);
    if (!rig) {
        return;
    }
    // Far from the camera (m_matrixF4's place is the model's from the eye, in view space): its animation's bones, the
    // simulation started again when it comes nearer (the clock's gap).
    const C44Matrix& place = model->m_matrixF4;
    float limit = g_config.maxDistance;
    if (limit > 0.0f && place.d0 * place.d0 + place.d1 * place.d1 + place.d2 * place.d2 > limit * limit) {
        s_far.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (s_frameModels.fetch_add(1, std::memory_order_relaxed) >= g_config.maxModels) {
        s_over.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    auto started = std::chrono::steady_clock::now();
    const Prepared& p = rig->prepared;
    const M2Data* data = model->m_shared->m_data;
    uint32_t boneCount = data->m_bones.m_count;
    for (const Body& b : p.bodies) {
        if (b.bone >= boneCount) {
            return;
        }
    }
    CheckPivots(*rig, data);

    ModelState* m;
    {
        std::lock_guard lock(s_stateLock);
        auto& slot = s_states[model];
        if (!slot) {
            slot = std::make_unique<ModelState>();
        }
        m = slot.get();
        m->seen = s_frame;
    }

    CM2Scene* scene = model->m_scene;
    const Affine viewInv = FromMatrix(scene->m_viewInv);
    const Affine view = FromMatrix(scene->m_view);
    uint32_t now = scene->m_time;
    bool reset = m->shared != model->m_shared || m->scene != scene || m->parent != model->m_attachParent || m->attachment != model->m_attachmentIndex
        || m->rig != rig || !m->primed || now - m->lastTime > RESET_GAP_MS || static_cast<int32_t>(now - m->lastTime) < 0;
    if (reset) {
        Prime(*m, model, rig);
        // The simulation's space: the world's, from the first body's bone.
        const Affine w = Then(FromMatrix(model->m_boneMatrices[p.bodies[0].bone]), viewInv);
        m->origin[0] = w.t[0];
        m->origin[1] = w.t[1];
        m->origin[2] = w.t[2];
    }

    m->animated.resize(p.bodies.size());
    for (size_t i = 0; i < p.bodies.size(); i++) {
        m->animated[i] = PoseFromView(model->m_boneMatrices[p.bodies[i].bone], viewInv, m->origin, p.bodies[i].rest);
    }

    // A body that follows its bone jumping (a teleport, a model moved): start again.
    for (size_t i = 0; i < p.bodies.size() && !reset; i++) {
        if (p.bodies[i].dynamic || i >= m->state.last.size()) {
            continue;
        }
        const V3 a = m->animated[i].origin;
        const V3 b = m->state.last[i].origin;
        float dx = a.x - b.x;
        float dy = a.y - b.y;
        float dz = a.z - b.z;
        reset = dx * dx + dy * dy + dz * dz > g_config.resetDistance * g_config.resetDistance;
    }

    thread_local std::vector<Obstacle> obstacles;
    obstacles.clear();
    if (!p.movingShapes.empty()) {
        WearerLegs(model, *m, viewInv, obstacles);
    }

    uint32_t steps = 0;
    if (reset) {
        Reset(p, m->state, m->animated.data());
        m->state.obstacles = obstacles;
        m->primed = true;
        s_resets.fetch_add(1, std::memory_order_relaxed);
    } else {
        V3 air {};
        bool blown = WindAt(model, *m, air);
        auto solving = std::chrono::steady_clock::now();
        steps = Advance(p, m->state, m->animated.data(), static_cast<float>(now - m->lastTime) * 0.001f, g_params, obstacles.data(),
            static_cast<uint32_t>(obstacles.size()), blown ? &air : nullptr);
        s_contacts.fetch_add(m->state.contacts, std::memory_order_relaxed);
        s_solverNs.fetch_add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - solving).count()),
            std::memory_order_relaxed);
        Rebase(*m);
    }
    m->lastTime = now;

    WriteBones(model, *m, *rig, view, reset);
    Count(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started).count()), steps, reset, p);
}

void SceneAnimated(CM2Scene* scene) {
    // Reset by every scene's animation: on the selection screen the world's scene exists without being animated, so
    // a count kept by the world's frame alone never went back to 0.
    s_frameModels.store(0, std::memory_order_relaxed);
    if (scene == s_worldScene || !s_worldScene) {
        Frame();
    }
}

void SetWorldScene(const CM2Scene* scene) {
    s_worldScene = scene;
}

}
