// SPDX-License-Identifier: GPL-3.0-or-later
// Model physics, ported from wxl-modern-m2 (physics/Physics.hpp, dev d63e6d52): a retail model's rig (the PFDC chunk or
// .phys file the converter carries at the model's end, Engine/Source/Model2/M2Rig.h) read when the model loads, and the
// model's bodies simulated in CM2Model::AnimateMT, once its bones are done, by the shared solver
// (ModernM2/physics/Solver.hpp). One model the client draws, one simulation: an item, a cloak, a creature, a doodad,
// the copies in a portrait or a model frame each their own. With physics off, the converter's baked rest pose stands.
//
// A bone's world place is its matrix (the scene's view space, as AnimateMT makes every bone) times the scene's
// m_viewInv. The simulated bodies are written back to their bones (and their bones' descendants) in view space; the
// bones of no other model are touched.
//
// The simulation starts again from the animated pose when the model's scene, file, parent or attachment changes, when
// its scene's clock jumps or stalls (over RESET_GAP_MS) and when a body that follows its bone jumps (resetDistance).
// Collisions: the rig's own shapes, and the wearer's legs (from its foot attachments 47 and 48 up to the pelvis).
// Wind (Engine/Source/Model2/M2Wind.h) pushes the moving shapes of the world scene's models only.

#ifndef ENGINE_SOURCE_MODEL2_M2PHYSICS_H
#define ENGINE_SOURCE_MODEL2_M2PHYSICS_H

#include <cstdint>

class CM2Model;
class CM2Scene;
class CM2Shared;

namespace M2Physics {

struct Config {
    bool on = true;
    int32_t stepHz = 240;
    float gravity = 10.7f;
    float damping = 0.0f;
    float bodyDamping = 1.25f;  // chosen by eye upstream
    float restSpring = 1.0f;
    bool weightless = true;
    bool idleMotors = false;
    float maxDistance = 100.0f; // yards from the camera; 0: no limit
    int32_t maxModels = 64;     // models simulated a frame at most
    float resetDistance = 4.0f;
    bool collisions = true;     // the rig's shapes kept apart and off the wearer's legs
    float legRadius = 0.09f;    // the wearer's legs' thickness, of a leg's length; 0: none
    float airDensity = 12.0f;   // the wind's push on the moving shapes; 0: no wind
    float runDrag = 0.0f;       // the share of the body's own run the air resists
};

// A clock gap after which a model starts again from its animated pose (a quarter second).
constexpr uint32_t RESET_GAP_MS = 250;

void Configure(const Config& config);
const Config& Current();
void SetOn(bool on);
bool On();

// From CM2Shared::FinishLoading, before M2Init: the rig the model carries read, fitted and kept for its models.
void Load(CM2Shared* shared);

// From CM2Shared's destructor: its rig and legs dropped.
void Forget(const CM2Shared* shared);

// From CM2Model::AnimateMT, its bones done. Any animate thread: one model at a time on it.
void Animate(CM2Model* model);

// At the head of every CM2Scene::Animate (main thread, before its animation phase): the frame's model budget counts
// afresh; for the world's scene, the frame's bookkeeping and the wind's step too.
void SceneAnimated(CM2Scene* scene);

// The world's scene, the only one whose models the wind blows (World::s_m2Scene, set and cleared with it).
void SetWorldScene(const CM2Scene* scene);

// Rigs read and refused since start.
struct LoadCounts {
    uint32_t read = 0;
    uint32_t refused = 0;
    uint32_t bodies = 0;
    uint32_t moving = 0;
};
LoadCounts Loaded();

}

#endif
