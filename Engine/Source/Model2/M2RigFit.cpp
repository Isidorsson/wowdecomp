// SPDX-License-Identifier: GPL-3.0-or-later

#include "Engine/Source/Model2/M2RigFit.h"

#include "Engine/Source/Model2/ModernM2/format/phys/Rig.hpp"

namespace M2Rig {

static void Scale(ModernM2::format::phys::Vec3& v, float by) {
    v.x *= by;
    v.y *= by;
    v.z *= by;
}

void Fit(ModernM2::format::phys::Rig& rig, const M2Rig::Carried& carried) {
    if (carried.scale == 1.0f && carried.shift[0] == 0.0f && carried.shift[1] == 0.0f && carried.shift[2] == 0.0f) {
        return;
    }

    float by = 1.0f / carried.scale;
    for (auto& body : rig.bodies) {
        body.position.x = (body.position.x - carried.shift[0]) * by;
        body.position.y = (body.position.y - carried.shift[1]) * by;
        body.position.z = (body.position.z - carried.shift[2]) * by;
    }
    for (auto& box : rig.boxes) {
        Scale(box.frame.origin, by);
        Scale(box.c, by);
    }
    for (auto& capsule : rig.capsules) {
        Scale(capsule.a, by);
        Scale(capsule.b, by);
        capsule.radius *= by;
    }
    for (auto& sphere : rig.spheres) {
        Scale(sphere.centre, by);
        sphere.radius *= by;
    }
    for (auto& vertex : rig.hullVertices) {
        Scale(vertex, by);
    }
    for (auto& weld : rig.welds) {
        Scale(weld.a.origin, by);
        Scale(weld.b.origin, by);
    }
    for (auto& spherical : rig.sphericals) {
        Scale(spherical.anchorA, by);
        Scale(spherical.anchorB, by);
    }
    for (auto& shoulder : rig.shoulders) {
        Scale(shoulder.a.origin, by);
        Scale(shoulder.b.origin, by);
    }
    for (auto& revolute : rig.revolutes) {
        Scale(revolute.a.origin, by);
        Scale(revolute.b.origin, by);
    }
    for (auto& prismatic : rig.prismatics) {
        Scale(prismatic.a.origin, by);
        Scale(prismatic.b.origin, by);
        prismatic.lowerLimit *= by;
        prismatic.upperLimit *= by;
    }
    for (auto& distance : rig.distances) {
        Scale(distance.anchorA, by);
        Scale(distance.anchorB, by);
    }
}

}
