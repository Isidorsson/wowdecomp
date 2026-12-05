// SPDX-License-Identifier: GPL-3.0-or-later
// The physics solver (physics/Solver.hpp): rigid bodies from a rig, stepped by extended position-based dynamics.

#include "Engine/Source/Model2/ModernM2/physics/Solver.hpp"

#include "Engine/Source/Model2/ModernM2/physics/SolverInternal.hpp"

#include <algorithm>
#include <cmath>

namespace ModernM2::physics
{
    using namespace detail;

    const char* Prepare(const format::phys::Rig& rig, uint32_t boneCount, bool weightless, Prepared& out, bool idleMotors, float massRatio,
                        float inertiaFloor)
    {
        using namespace format::phys;
        out = Prepared{};
        std::vector<M3> tensors;   ///< each body's inertia about its centre, for the floor below
        std::vector<float> masses;
        if (const char* why = Check(rig, boneCount))
            return why;
        for (const format::phys::Body& fb : rig.bodies)
        {
            physics::Body b;
            b.bone = fb.bone;
            b.rest = Of(fb.position);
            // Dynamic: type 1 whose 0x24 is not 0 (with 0 the body takes its transform from its parent bone even if its
            // type says dynamic; not confirmed beyond that).
            b.dynamic = fb.type == 1 && (fb.unk1 != 0.0f || weightless);
            b.linearDamping = std::max(fb.drag, 0.0f);
            b.angularDamping = std::max(fb.unk1, 0.0f);
            float mass = 0.0f;
            V3 centre{};
            std::vector<std::pair<float, std::pair<V3, M3>>> parts;
            for (uint32_t k = 0; k < fb.shapeCount; ++k)
            {
                float m;
                V3 c;
                M3 i;
                if (ShapeMass(rig, rig.shapes[fb.shapeIndex + k], m, c, i) && m > 0.0f)
                {
                    parts.push_back({m, {c, i}});
                    mass += m;
                    centre = centre + c * m;
                }
            }
            M3 inertia;
            if (mass > 0.0f)
            {
                centre = centre * (1.0f / mass);
                for (const auto& [m, ci] : parts)
                    inertia = Add(inertia, Add(ci.second, Shift(m, ci.first - centre)));
            }
            else
            {
                // No shape: a small ball at the origin (a choice).
                mass = 1.0f;
                inertia = AxisTensor(0.4f * 0.05f * 0.05f, 0.0f, {});
            }
            b.com = centre;
            b.invMass = 1.0f / mass;
            if (!Invert(inertia, b.invInertia))
                b.dynamic = false;
            tensors.push_back(inertia);
            masses.push_back(mass);
            out.dynamicBodies += b.dynamic;
            out.bodies.push_back(b);
        }
        if (!out.dynamicBodies)
            return "no body moves (every body kinematic, or its weight 0)";

        for (const format::phys::Joint& fj : rig.joints)
        {
            physics::Joint j;
            j.a = static_cast<uint16_t>(fj.bodyA);
            j.b = static_cast<uint16_t>(fj.bodyB);
            auto frames = [&](const format::phys::Frame& a, const format::phys::Frame& b) {
                j.anchorA = Of(a.origin);
                j.anchorB = Of(b.origin);
                j.frameA = FromAxes(Of(a.x), Of(a.y), Of(a.z));
                j.frameB = FromAxes(Of(b.x), Of(b.y), Of(b.z));
            };
            switch (static_cast<JointType>(fj.type))
            {
                case JointType::Shoulder:
                {
                    const Shoulder& s = rig.shoulders[fj.index];
                    frames(s.a, s.b);
                    j.kind = Kind::Shoulder;
                    j.twistLo = s.lowerTwistAngle * kDegrees;
                    j.twistHi = s.upperTwistAngle * kDegrees;
                    j.cone = s.coneAngle * kDegrees;
                    j.cosCone = std::cos(j.cone);
                    // The motor's frequency and damping ratio, read as a spring toward the modelled pose, for a motor in
                    // position mode only (motorMode 1 is the position mode, with a frequency above 0; 2 is the velocity
                    // mode): a joint's spring (hertz, damping ratio) pulls whatever its motor's torque. Mode 0 (180940,
                    // 250104, the kelp elemental): no pull. What retail does beyond that is not confirmed.
                    if (s.motorMode == 1 || idleMotors)
                    {
                        j.angularHz = s.motorFrequencyHz;
                        j.angularDamping = s.motorDampingRatio;
                    }
                    break;
                }
                case JointType::Weld:
                {
                    const Weld& w = rig.welds[fj.index];
                    frames(w.a, w.b);
                    j.kind = Kind::Weld;
                    j.angularHz = w.angularFrequencyHz;
                    j.angularDamping = w.angularDampingRatio;
                    j.linearHz = w.linearFrequencyHz;
                    j.linearDamping = w.linearDampingRatio;
                    break;
                }
                case JointType::Revolute:
                {
                    const Revolute& r = rig.revolutes[fj.index];
                    frames(r.a, r.b);
                    j.kind = Kind::Hinge;
                    j.hingeLo = r.lowerAngle * kDegrees;
                    j.hingeHi = r.upperAngle * kDegrees;
                    j.limited = r.lowerAngle < r.upperAngle;
                    if (r.motorMode == 1 || idleMotors)
                    {
                        j.angularHz = r.motorFrequencyHz;
                        j.angularDamping = r.motorDampingRatio;
                    }
                    break;
                }
                case JointType::Prismatic:
                {
                    const Prismatic& r = rig.prismatics[fj.index];
                    frames(r.a, r.b);
                    j.kind = Kind::Weld; // held as a rigid weld (a stand-in)
                    ++out.standIns;
                    break;
                }
                case JointType::Spherical:
                {
                    const Spherical& s = rig.sphericals[fj.index];
                    j.anchorA = Of(s.anchorA);
                    j.anchorB = Of(s.anchorB);
                    j.kind = Kind::Ball;
                    break;
                }
                case JointType::Distance:
                {
                    const Distance& d = rig.distances[fj.index];
                    j.anchorA = Of(d.anchorA);
                    j.anchorB = Of(d.anchorB);
                    j.kind = Kind::Distance;
                    const V3 pa = out.bodies[j.a].rest + j.anchorA, pb = out.bodies[j.b].rest + j.anchorB;
                    j.length = Length(pb - pa);
                    ++out.standIns;
                    break;
                }
                default:
                    continue;
            }
            out.joints.push_back(j);
        }

        // A moving body's turn no easier than a rod's about its farthest anchor: inertia at least mass * r^2 / 3 about
        // the axes across the line from its centre to that anchor, r its length (inertiaFloor times), the axes that
        // swing the anchor; a long capsule hung from its end already has it (180940's pendants, 250104's strips: their
        // inertia unchanged). A helmet's link has its capsule's own, a fifth of that: its corrections at an anchor
        // 0.125 yd off its centre turned it by tens of degrees a pass, and its chain's joints never held (0.07 to 0.15
        // yd apart, cones of 45 degrees at 100 to 170). The floor is a choice (the files give shapes, not inertias).
        if (inertiaFloor > 0.0f)
        {
            std::vector<V3> reach(out.bodies.size());
            auto further = [](V3& r, V3 d) {
                if (Dot(d, d) > Dot(r, r))
                    r = d;
            };
            for (const physics::Joint& j : out.joints)
            {
                further(reach[j.a], j.anchorA - out.bodies[j.a].com);
                further(reach[j.b], j.anchorB - out.bodies[j.b].com);
            }
            for (size_t i = 0; i < out.bodies.size(); ++i)
            {
                physics::Body& b = out.bodies[i];
                const float r = Length(reach[i]);
                if (!b.dynamic || r <= 1e-4f)
                    continue;
                const float floor = inertiaFloor * masses[i] * r * r / 3.0f;
                const V3 d = reach[i] * (1.0f / r);
                // Two axes across d; the tensor's least inertia about them.
                const V3 e1 = Unit(std::fabs(d.z) < 0.9f ? Cross(d, {0, 0, 1}) : Cross(d, {1, 0, 0})), e2 = Cross(d, e1);
                M3 t = tensors[i];
                const float across = std::min(Dot(e1, Apply(t.m, e1)), Dot(e2, Apply(t.m, e2)));
                if (across >= floor)
                    continue;
                // Raised by (floor - across) about every axis across d: I + k (Id - d d^T).
                t = Add(t, AxisTensor(floor - across, -(floor - across), d));
                float inv[9];
                if (Invert(t, inv))
                    std::copy(inv, inv + 9, b.invInertia);
            }
        }

        // A moving body much lighter than a moving body it is joined to (a helmet's link of 4 between the rig's root and
        // an end of 19) is weighed up to massRatio times less than it: a chain solved joint by joint holds
        // then (a choice; the files' masses are density times volume). Repeated so a chain's light links all take it.
        if (massRatio > 0.0f)
        {
            for (int round = 0; round < 4; ++round)
                for (const Joint& j : out.joints)
                {
                    physics::Body& a = out.bodies[j.a];
                    physics::Body& b = out.bodies[j.b];
                    if (!a.dynamic || !b.dynamic)
                        continue;
                    for (int side = 0; side < 2; ++side)
                    {
                        physics::Body& light = side ? b : a;
                        const physics::Body& heavy = side ? a : b;
                        // invMass larger than massRatio times the other's: scale it (and its inertia) down.
                        if (light.invMass > heavy.invMass * massRatio)
                        {
                            const float k = heavy.invMass * massRatio / light.invMass;
                            light.invMass *= k;
                            for (float& v : light.invInertia)
                                v *= k;
                        }
                    }
                }
        }

        // The collision shapes: every body's, a kinematic body's too.
        for (uint32_t bi = 0; bi < rig.bodies.size(); ++bi)
        {
            const format::phys::Body& fb = rig.bodies[bi];
            for (uint32_t k = 0; k < fb.shapeCount; ++k)
            {
                const format::phys::Shape& fs = rig.shapes[fb.shapeIndex + k];
                CollisionShape c;
                c.body = static_cast<uint16_t>(bi);
                c.windFactor = std::isfinite(fs.x18) ? std::max(fs.x18, 0.0f) : 1.0f;
                switch (static_cast<ShapeType>(fs.type))
                {
                    case ShapeType::Capsule:
                    {
                        const auto& cap = rig.capsules[fs.index];
                        c.a = Of(cap.a), c.b = Of(cap.b), c.radius = std::max(cap.radius, 0.0f);
                        break;
                    }
                    case ShapeType::Sphere:
                    {
                        const auto& sp = rig.spheres[fs.index];
                        c.a = c.b = Of(sp.centre), c.radius = std::max(sp.radius, 0.0f);
                        break;
                    }
                    case ShapeType::Box:
                    {
                        // BOXS: its frame (rows: axes, then the centre) and its last vector, read as the half extents (not confirmed).
                        const auto& bx = rig.boxes[fs.index];
                        const V3 axes[3] = {Unit(Of(bx.frame.x)), Unit(Of(bx.frame.y)), Unit(Of(bx.frame.z))};
                        const V3 e{std::fabs(bx.c.x), std::fabs(bx.c.y), std::fabs(bx.c.z)};
                        std::vector<V3> corners;
                        for (int m = 0; m < 8; ++m)
                            corners.push_back(Of(bx.frame.origin) + axes[0] * ((m & 1) ? e.x : -e.x) + axes[1] * ((m & 2) ? e.y : -e.y) +
                                              axes[2] * ((m & 4) ? e.z : -e.z));
                        BoxOf(corners, c);
                        break;
                    }
                    case ShapeType::Polytope:
                    {
                        const auto& py = rig.polytopes[fs.index];
                        if (!py.count || py.first + py.count > rig.hullVertices.size())
                            continue;
                        std::vector<V3> points;
                        for (uint32_t v = 0; v < py.count; ++v)
                            points.push_back(Of(rig.hullVertices[py.first + v]));
                        BoxOf(points, c);
                        break;
                    }
                    default:
                        continue;
                }
                if (c.box)
                    c.bound = Length(c.half) + c.radius;
                else
                    c.bound = Length(c.b - c.a) * 0.5f + c.radius;
                if (out.bodies[bi].dynamic)
                    out.movingShapes.push_back(static_cast<uint16_t>(out.shapes.size()));
                out.shapes.push_back(c);
            }
        }

        // The body each moving body hangs from (its first joint as the joint's second body), for the wind's air.
        out.hangsFrom.assign(out.bodies.size(), int16_t(-1));
        for (const physics::Joint& j : out.joints)
            if (out.bodies[j.b].dynamic && out.hangsFrom[j.b] < 0 && j.a != j.b)
                out.hangsFrom[j.b] = static_cast<int16_t>(j.a);

        // The pairs kept apart, as the rig rests (every body at its file's place).
        auto joined = [&](uint16_t a, uint16_t b) {
            for (const physics::Joint& j : out.joints)
                if ((j.a == a && j.b == b) || (j.a == b && j.b == a))
                    return true;
            return false;
        };
        auto atRest = [&](uint16_t i) {
            const CollisionShape& c = out.shapes[i];
            const physics::Body& b = out.bodies[c.body];
            BodyState st;
            st.x = b.rest + b.com;
            return PlaceShape(c, b, st, 1.0f);
        };
        for (uint16_t i = 0; i < out.shapes.size(); ++i)
            for (uint16_t k = i + 1; k < out.shapes.size(); ++k)
            {
                const uint16_t a = out.shapes[i].body, b = out.shapes[k].body;
                if (a == b || (!out.bodies[a].dynamic && !out.bodies[b].dynamic) || joined(a, b))
                    continue;
                V3 ca, n;
                if (Depth(atRest(i), atRest(k), ca, n) > 0.0f)
                {
                    ++out.restOverlaps;
                    continue;
                }
                out.pairs.push_back({i, k});
            }
        return nullptr;
    }

    void Reset(const Prepared& p, State& s, const Pose* animated)
    {
        s.bodies.assign(p.bodies.size(), BodyState{});
        s.last.assign(animated, animated + p.bodies.size());
        for (size_t i = 0; i < p.bodies.size(); ++i)
        {
            BodyState& b = s.bodies[i];
            Place(p.bodies[i], animated[i], b);
            b.xPrev = b.x;
            b.qPrev = b.q;
            b.v = b.w = {};
        }
    }

    Pose PoseOf(const Prepared& p, const State& s, uint32_t i, const Pose* animated)
    {
        if (!p.bodies[i].dynamic || i >= s.bodies.size())
            return animated[i];
        const BodyState& st = s.bodies[i];
        Pose out;
        out.rotation = st.q;
        out.scale = animated[i].scale;
        out.origin = st.x - Rotate(st.q, p.bodies[i].com * out.scale);
        return out;
    }
}
