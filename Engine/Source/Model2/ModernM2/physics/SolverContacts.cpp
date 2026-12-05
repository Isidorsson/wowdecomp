// SPDX-License-Identifier: GPL-3.0-or-later
// The solver's contacts (physics/SolverInternal.hpp): shapes placed in the simulation's space, how deep two cross, and the
// push that separates them.

#include "Engine/Source/Model2/ModernM2/physics/SolverInternal.hpp"

#include <algorithm>
#include <cmath>

namespace ModernM2::physics::detail
{
    Placed PlaceShape(const CollisionShape& c, const Body& body, const BodyState& st, float scale)
    {
        Placed o;
        o.box = c.box;
        o.radius = c.radius * scale;
        o.bound = c.bound * scale;
        o.a = st.x + Rotate(st.q, (c.a - body.com) * scale);
        if (c.box)
        {
            for (int k = 0; k < 3; ++k)
                o.axis[k] = Rotate(st.q, c.axis[k]);
            o.half[0] = c.half.x * scale, o.half[1] = c.half.y * scale, o.half[2] = c.half.z * scale;
            o.mid = o.a;
        }
        else
        {
            o.b = st.x + Rotate(st.q, (c.b - body.com) * scale);
            o.mid = (o.a + o.b) * 0.5f;
        }
        return o;
    }

    Placed PlaceObstacle(const Obstacle& c)
    {
        Placed o;
        o.a = c.a, o.b = c.b, o.mid = (c.a + c.b) * 0.5f;
        o.radius = c.radius;
        o.bound = Length(c.b - c.a) * 0.5f + c.radius;
        return o;
    }

namespace
{
    V3 ClosestOnSegment(V3 a, V3 b, V3 p)
    {
        const V3 ab = b - a;
        const float l2 = Dot(ab, ab);
        return l2 > 1e-12f ? a + ab * std::clamp(Dot(p - a, ab) / l2, 0.0f, 1.0f) : a;
    }

    V3 Closest(const Placed& s, V3 p)
    {
        if (!s.box)
            return ClosestOnSegment(s.a, s.b, p);
        const V3 d = p - s.a;
        V3 out = s.a;
        for (int k = 0; k < 3; ++k)
            out = out + s.axis[k] * std::clamp(Dot(d, s.axis[k]), -s.half[k], s.half[k]);
        return out;
    }

    /// The closest points of segments p1 q1 and p2 q2 (Ericson, Real-Time Collision Detection, 5.1.9).
    void SegmentSegment(V3 p1, V3 q1, V3 p2, V3 q2, V3& c1, V3& c2)
    {
        const V3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
        const float a = Dot(d1, d1), e = Dot(d2, d2), f = Dot(d2, r);
        float s = 0.0f, t = 0.0f;
        if (a <= 1e-12f && e <= 1e-12f)
        {
        }
        else if (a <= 1e-12f)
        {
            t = std::clamp(f / e, 0.0f, 1.0f);
        }
        else
        {
            const float c = Dot(d1, r);
            if (e <= 1e-12f)
            {
                s = std::clamp(-c / a, 0.0f, 1.0f);
            }
            else
            {
                const float b = Dot(d1, d2), denom = a * e - b * b;
                s = denom > 1e-12f ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
                t = (b * s + f) / e;
                if (t < 0.0f)
                    t = 0.0f, s = std::clamp(-c / a, 0.0f, 1.0f);
                else if (t > 1.0f)
                    t = 1.0f, s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
        c1 = p1 + d1 * s;
        c2 = p2 + d2 * t;
    }

    /// The closest points of two cores: two segments in closed form, a box by alternating projections (the closest
    /// point of one core to the other's, back and forth: they reach the closest pair of two convex sets).
    void Cores(const Placed& A, const Placed& B, V3& ca, V3& cb)
    {
        if (!A.box && !B.box)
        {
            SegmentSegment(A.a, A.b, B.a, B.b, ca, cb);
            return;
        }
        ca = A.mid;
        for (int i = 0; i < 6; ++i)
        {
            cb = Closest(B, ca);
            ca = Closest(A, cb);
        }
        cb = Closest(B, ca);
    }
}

    /// How deep two shapes cross (negative: the gap between them), and the direction from A to B.
    float Depth(const Placed& A, const Placed& B, V3& ca, V3& n)
    {
        const V3 mid = B.mid - A.mid;
        const float reach = A.bound + B.bound;
        if (Dot(mid, mid) > reach * reach)
            return -1.0f;
        // Then A's sphere against B's core (a long leg's sphere is a poor first test).
        const V3 near = Closest(B, A.mid) - A.mid;
        const float reachCore = A.bound + B.radius;
        if (Dot(near, near) > reachCore * reachCore)
            return -1.0f;
        V3 cb;
        Cores(A, B, ca, cb);
        const V3 d = cb - ca;
        const float l = Length(d);
        n = l > 1e-6f ? d * (1.0f / l) : Unit(mid);
        if (Length(n) < 0.5f)
            return -1.0f;
        return A.radius + B.radius - l;
    }

    /// Pushes two crossing shapes apart, their surfaces' deepest points along the cores' closest points (XPBD
    /// contact, with no friction nor restitution: a choice). Returns whether they crossed.
    bool Separate(BodyState& A, const Inverse& ia, const Placed& sa, BodyState& B, const Inverse& ib, const Placed& sb)
    {
        V3 ca, n;
        const float depth = Depth(sa, sb, ca, n);
        if (depth <= 0.0f)
            return false;
        const V3 pa = ca + n * sa.radius, pb = pa - n * depth; // B's surface, inside A's by `depth`
        Positional(A, ia, B, ib, pa - A.x, pb - B.x, pb - pa, 0.0f);
        return true;
    }
}

namespace ModernM2::physics
{
    using namespace detail;

    float Deepest(const Prepared& p, const State& s, const Pose* animated, const Obstacle* obstacles, uint32_t obstacleCount)
    {
        if (s.bodies.size() != p.bodies.size())
            return 0.0f;
        float deepest = 0.0f;
        V3 ca, n;
        auto placed = [&](uint16_t i) {
            const CollisionShape& c = p.shapes[i];
            return PlaceShape(c, p.bodies[c.body], s.bodies[c.body], animated[c.body].scale);
        };
        for (const auto& [i, k] : p.pairs)
            deepest = std::max(deepest, Depth(placed(i), placed(k), ca, n));
        for (const uint16_t i : p.movingShapes)
            for (uint32_t k = 0; k < obstacleCount; ++k)
                deepest = std::max(deepest, Depth(PlaceObstacle(obstacles[k]), placed(i), ca, n));
        return deepest;
    }
}
