#include "Engine/Source/Model2/M2RigFit.h"
#include "Engine/Source/Model2/ModernM2/format/phys/Rig.hpp"
#include "Tools/Tests/Check.h"
#include <cmath>

// A helm fitted onto a 3.3.5 head had its points moved to (p - shift) / scale (HelmFit.cpp); its rig must follow,
// or its bodies hang off the bones they move.

using ModernM2::format::phys::Rig;

static bool Near(float a, float b) {
    return std::fabs(a - b) < 1e-5f;
}

static M2Rig::Carried Fitted(float scale, float shiftX, float shiftZ) {
    M2Rig::Carried carried;
    carried.scale = scale;
    carried.shift[0] = shiftX;
    carried.shift[2] = shiftZ;
    return carried;
}

TEST(FittedRigBodiesMoveAsTheModelsPoints) {
    Rig rig;
    rig.bodies.resize(1);
    rig.bodies[0].position = { 1.0f, 0.5f, 2.0f };

    M2Rig::Fit(rig, Fitted(2.0f, 0.2f, 0.4f));
    CHECK(Near(rig.bodies[0].position.x, 0.4f) && Near(rig.bodies[0].position.y, 0.25f) && Near(rig.bodies[0].position.z, 0.8f));
}

TEST(FittedRigLengthsScaleWithoutTheShift) {
    Rig rig;
    rig.capsules.push_back({ { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f }, 0.5f });
    rig.spheres.push_back({ { 2.0f, 0.0f, 0.0f }, 0.25f });
    rig.shoulders.resize(1);
    rig.shoulders[0].a.origin = { 0.0f, 0.0f, 4.0f };
    rig.shoulders[0].a.z = { 0.0f, 0.0f, 1.0f };
    rig.prismatics.resize(1);
    rig.prismatics[0].upperLimit = 1.0f;

    M2Rig::Fit(rig, Fitted(2.0f, 0.2f, 0.4f));
    CHECK(Near(rig.capsules[0].a.z, 0.5f) && Near(rig.capsules[0].radius, 0.25f));
    CHECK(Near(rig.spheres[0].centre.x, 1.0f) && Near(rig.spheres[0].radius, 0.125f));
    CHECK(Near(rig.shoulders[0].a.origin.z, 2.0f) && Near(rig.shoulders[0].a.z.z, 1.0f));
    CHECK(Near(rig.prismatics[0].upperLimit, 0.5f));
}

TEST(UnfittedRigIsLeftAlone) {
    Rig rig;
    rig.bodies.resize(1);
    rig.bodies[0].position = { 1.0f, 0.5f, 2.0f };
    rig.capsules.push_back({ { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f }, 0.5f });

    M2Rig::Fit(rig, M2Rig::Carried {});
    CHECK(rig.bodies[0].position.x == 1.0f && rig.bodies[0].position.z == 2.0f && rig.capsules[0].radius == 0.5f);
}
