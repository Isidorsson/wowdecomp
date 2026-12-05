// SPDX-License-Identifier: GPL-3.0-or-later
// Model physics (M2Physics.h): rigs read with their models, and the settings they follow. Ported from wxl-modern-m2
// physics/Physics.cpp (dev d63e6d52); the rig comes from the converted model's own end instead of an SFile read.

#include "Engine/Source/Model2/M2PhysicsDetail.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Model2/M2Data.h"
#include "Engine/Source/Model2/M2RigFit.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/Model2/ModernM2/format/phys/Rig.hpp"

#include <algorithm>
#include <mutex>
#include <unordered_set>

namespace M2Physics {

namespace Detail {

static Params ParamsFor(const Config& c) {
    Params p;
    p.stepHz = static_cast<float>(std::clamp(c.stepHz, 30, 960));
    p.gravity = c.gravity;
    p.damping = c.damping;
    p.bodyDamping = c.bodyDamping;
    p.restSpring = c.restSpring;
    p.collisions = c.collisions;
    p.airDensity = std::max(c.airDensity, 0.0f);
    p.runDrag = std::clamp(c.runDrag, 0.0f, 1.0f);
    return p;
}

Config g_config;
Params g_params = ParamsFor(g_config);
std::shared_mutex g_rigLock;
std::unordered_map<const CM2Shared*, std::unique_ptr<Rig>> g_rigs;
std::shared_mutex g_legLock;
std::unordered_map<const CM2Shared*, std::unique_ptr<Legs>> g_legs;

Rig* RigOf(const CM2Shared* shared) {
    std::shared_lock lock(g_rigLock);
    auto it = g_rigs.find(shared);
    return it == g_rigs.end() ? nullptr : it->second.get();
}

}

using namespace Detail;

namespace {

std::atomic<bool> s_on { true };
std::unordered_set<std::string> s_toldFiles; // files whose rig was told (once each), under g_rigLock
LoadCounts s_loaded;                         // under g_rigLock

void Tell(const Config& c) {
    Blizzard::Log::Printf(1, LOG_FILE,
        "physics: model rigs %s (steps of 1/%.0f s, gravity %g yd/s2, the files' damping x%g, added damping %g/s, springs x%g, "
        "weightless bodies %s, motors not in position mode %s, within %g yd, %d models a frame at most); collisions %s, the "
        "wearer's legs %s (%g of a leg's length); wind %s (air density %g, run drag %g)\n",
        c.on ? "simulated" : "left to their animation", g_params.stepHz, c.gravity, c.bodyDamping, c.damping, c.restSpring,
        c.weightless ? "moved" : "on their bones", c.idleMotors ? "pulling" : "idle", c.maxDistance, c.maxModels,
        c.collisions ? "on" : "off", c.collisions && c.legRadius > 0.0f ? "kept off" : "not kept off", c.legRadius,
        c.airDensity > 0.0f ? "pushing the moving shapes" : "off", c.airDensity, c.runDrag);
}

void TellRig(const CM2Shared* shared, const Rig& made, size_t bytes, uint16_t version, const M2Rig::Carried& carried) {
    uint32_t kinds[5] = {};
    for (const Joint& joint : made.prepared.joints) {
        kinds[static_cast<int>(joint.kind)]++;
    }
    const Prepared& p = made.prepared;
    Blizzard::Log::Printf(1, LOG_FILE,
        "physics: %s: rig read (%zu bytes, PHYS %u, fit x%g shift %g %g %g): %zu bodies (%u moving), %zu joints (%u shoulder, "
        "%u weld, %u hinge, %u ball, %u distance; %u stood in for), %zu shapes (%zu on moving bodies), %zu pairs kept apart "
        "(%u crossing at rest left out)\n",
        shared->m_fileName, bytes, version, 1.0f / carried.scale, carried.shift[0], carried.shift[1], carried.shift[2],
        p.bodies.size(), p.dynamicBodies, p.joints.size(), kinds[1], kinds[2], kinds[3], kinds[0], kinds[4], p.standIns,
        p.shapes.size(), p.movingShapes.size(), p.pairs.size(), p.restOverlaps);
}

}

void Configure(const Config& c) {
    g_config = c;
    g_params = ParamsFor(c);
    s_on.store(c.on);
    Tell(c);
}

const Config& Current() {
    return g_config;
}

void SetOn(bool on) {
    if (on == s_on.load()) {
        return;
    }
    Config c = g_config;
    c.on = on;
    Configure(c);
}

bool On() {
    return s_on.load(std::memory_order_relaxed);
}

void Load(CM2Shared* shared) {
    M2Rig::Carried carried;
    if (!shared || !shared->m_data || !M2Rig::Find(reinterpret_cast<const uint8_t*>(shared->m_data), shared->m_fileSize, carried)) {
        return;
    }

    // Before M2Init: the bone count is the header's own, not yet relocated.
    uint32_t boneCount = shared->m_data->m_bones.m_count;
    ModernM2::format::phys::Rig rig;
    const char* why = ModernM2::format::phys::Read({ carried.bytes, carried.size }, rig);
    auto made = std::make_unique<Rig>();
    made->file = shared->m_fileName;
    if (!why) {
        M2Rig::Fit(rig, carried);
        why = Prepare(rig, boneCount, g_config.weightless, made->prepared, g_config.idleMotors);
    }

    std::unique_lock lock(g_rigLock);
    bool tell = s_toldFiles.size() < 4096 && s_toldFiles.insert(made->file).second;
    if (why) {
        s_loaded.refused++;
        if (tell) {
            Blizzard::Log::Printf(1, LOG_FILE, "physics: %s: not simulated: %s\n", shared->m_fileName, why);
        }
        return;
    }

    if (tell) {
        TellRig(shared, *made, carried.size, rig.version, carried);
    }
    s_loaded.read++;
    s_loaded.bodies += static_cast<uint32_t>(made->prepared.bodies.size());
    s_loaded.moving += made->prepared.dynamicBodies;
    g_rigs[shared] = std::move(made);
}

LoadCounts Loaded() {
    std::shared_lock lock(g_rigLock);
    return s_loaded;
}

void Forget(const CM2Shared* shared) {
    if (!shared) {
        return;
    }
    {
        std::unique_lock lock(g_rigLock);
        g_rigs.erase(shared);
    }
    std::unique_lock lock(g_legLock);
    g_legs.erase(shared);
}

}
