// SPDX-License-Identifier: GPL-3.0-or-later
// Declarations shared by the pieces of the model physics (ported from wxl-modern-m2 physics/PhysicsDetail.hpp):
// M2Physics.cpp (rigs and settings), M2PhysicsStep.cpp (the frame stepping), M2PhysicsLegs.cpp (a wearer's legs),
// M2PhysicsSpace.cpp (the bone spaces). Not part of the module's interface.

#ifndef ENGINE_SOURCE_MODEL2_M2PHYSICSDETAIL_H
#define ENGINE_SOURCE_MODEL2_M2PHYSICSDETAIL_H

#include "Engine/Source/Model2/M2Physics.h"
#include "Engine/Source/Model2/M2Rig.h"
#include "Engine/Source/Model2/ModernM2/physics/Solver.hpp"

#include <atomic>
#include <memory>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

class C44Matrix;

namespace M2Physics::Detail {

using namespace ModernM2::physics;

constexpr const char* LOG_FILE = "Logs/M2Physics.log";

extern Config g_config;
extern Params g_params;

// A shared model's rig, made bodies (kept until the shared model goes).
struct Rig {
    Prepared prepared;
    std::string file;
    std::atomic<bool> checked { false }; // its bodies' places checked against its bones' pivots (told once)
};

extern std::shared_mutex g_rigLock;
extern std::unordered_map<const CM2Shared*, std::unique_ptr<Rig>> g_rigs;

// A wearer's legs: per leg, the bones whose pivots make it, foot first, up to the bone below the one both feet hang
// from (the pelvis).
struct Legs {
    std::vector<std::vector<uint16_t>> chains;
};

extern std::shared_mutex g_legLock;
extern std::unordered_map<const CM2Shared*, std::unique_ptr<Legs>> g_legs; // by the wearer's shared model

// The rig made of a shared model's file, or null.
Rig* RigOf(const CM2Shared* shared);

// A wearer's legs, found from its shared model's bones at the first call and kept (M2PhysicsLegs.cpp).
const Legs* LegsOf(const CM2Shared* shared);

// A row-vector affine transform (C44Matrix without its last column): p' = p * m + t.
struct Affine {
    float m[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    float t[3] = {};
};

// M2PhysicsSpace.cpp
Affine FromMatrix(const C44Matrix& c);
void ToMatrix(const Affine& a, C44Matrix& c);
Affine Then(const Affine& a, const Affine& b);
bool Inverse(const Affine& a, Affine& o);
V3 Point(const float* p, const Affine& a);
Pose PoseFromView(const C44Matrix& bone, const Affine& viewInv, const double* origin, const V3& rest);
Affine ViewFromPose(const Pose& pose, const V3& rest, const double* origin, const Affine& view);

}

#endif
