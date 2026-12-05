// SPDX-License-Identifier: GPL-3.0-or-later
// The solver's stepping (physics/Solver.hpp): the wind's push on a shape and a frame advanced in steps (integration, joints,
// contacts, damping).

#include "Engine/Source/Model2/ModernM2/physics/SolverInternal.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ModernM2::physics
{
    using namespace detail;

    V3 WindForce(const CollisionShape& c, const Body& b, const BodyState& st, float scale, V3 wind, V3 carriedAtShape, float density,
                 float runDrag, V3* at, float* airSpeed)
    {
        // The shape's middle and its velocity (the body's motion carried to it).
        const V3 a = st.x + Rotate(st.q, (c.a - b.com) * scale);
        const V3 mid = c.box ? a : (a + (st.x + Rotate(st.q, (c.b - b.com) * scale))) * 0.5f;
        if (at)
            *at = mid;
        const V3 vShape = st.v + Cross(st.w, mid - st.x);
        // The relative air velocity = wind - drag x shapeVelocity, with the air carried by the body it hangs from
        // unless runDrag says the world's still air (a choice: the look validated without wind is the runDrag 0 one).
        const V3 u = wind * c.windFactor - (vShape - carriedAtShape * (1.0f - runDrag));
        const float speed = Length(u);
        if (airSpeed)
            *airSpeed = speed;
        if (speed < 1e-5f || !(density > 0.0f))
            return {};
        const V3 dir = u * (1.0f / speed);
        const float r = c.radius * scale;
        float area = kPi * r * r;
        if (c.box)
        {
            // A box's shadow along dir (4 x the sum of each face's area times |its normal . dir|), its core grown by r.
            V3 h{c.half.x * scale + r, c.half.y * scale + r, c.half.z * scale + r};
            const V3 n0 = Rotate(st.q, c.axis[0]), n1 = Rotate(st.q, c.axis[1]), n2 = Rotate(st.q, c.axis[2]);
            area = 4.0f * (std::fabs(Dot(n0, dir)) * h.y * h.z + std::fabs(Dot(n1, dir)) * h.x * h.z + std::fabs(Dot(n2, dir)) * h.x * h.y);
        }
        else
        {
            // A capsule: the 2D width "2 r + |d x dir|" made a shadow: its ends' disc and its side's rectangle.
            const V3 d = Rotate(st.q, (c.b - c.a) * scale);
            area += 2.0f * r * Length(Cross(d, dir));
        }
        return dir * (0.5f * density * area * speed * speed);
    }

    uint32_t Advance(const Prepared& p, State& s, const Pose* animated, float dt, const Params& params, const Obstacle* obstacles,
                     uint32_t obstacleCount, const V3* wind)
    {
        s.contacts = 0;
        if (s.bodies.size() != p.bodies.size())
        {
            Reset(p, s, animated);
            return 0;
        }
        dt = std::min(dt, params.maxFrame);
        if (!(dt > 0.0f))
            return 0;
        const float rate = std::max(params.stepHz, 15.0f);
        // At most kMaxSteps a frame: a slow frame takes longer steps rather than more of them (a choice).
        const uint32_t steps = std::min<uint32_t>(std::max<uint32_t>(1, static_cast<uint32_t>(std::ceil(dt * rate - 0.001f))), params.maxSteps ? params.maxSteps : kMaxSteps);
        const float h = dt / float(steps);
        const V3 gravity{0.0f, 0.0f, -params.gravity};
        const float damp = std::min(1.0f, params.damping * h);
        const size_t n = p.bodies.size();
        const bool collide = params.collisions && (!p.pairs.empty() || (obstacleCount && !p.movingShapes.empty()));
        const bool glide = s.obstacles.size() == obstacleCount;
        const V3 air = wind ? *wind : V3{};
        // The wind's push (WindForce), only with a density, and air moving or the run's drag asked: without both, every
        // step is the one validated before the wind.
        const bool blown = params.airDensity > 0.0f && !p.movingShapes.empty() && p.hangsFrom.size() == p.bodies.size() &&
                           (Dot(air, air) > 1e-8f || params.runDrag > 0.0f);
        thread_local std::vector<V3> pushes, turns;
        thread_local std::vector<Placed> placedObstacles;
        static const BodyState kStill{};
        static const Inverse kFixed{};

        for (uint32_t step = 0; step < steps; ++step)
        {
            const float t = float(step + 1) / float(steps);
            // The obstacles at this step: from their last places to the new ones.
            if (collide)
            {
                placedObstacles.resize(obstacleCount);
                for (uint32_t k = 0; k < obstacleCount; ++k)
                {
                    Obstacle o = obstacles[k];
                    if (glide)
                    {
                        const Obstacle& w = s.obstacles[k];
                        o.a = w.a + (o.a - w.a) * t;
                        o.b = w.b + (o.b - w.b) * t;
                    }
                    placedObstacles[k] = PlaceObstacle(o);
                }
            }
            // The wind: each moving shape's push at the step's start, summed on its body as an acceleration and a turn.
            if (blown)
            {
                pushes.assign(n, V3{});
                turns.assign(n, V3{});
                for (const uint16_t si : p.movingShapes)
                {
                    const CollisionShape& c = p.shapes[si];
                    const Body& b = p.bodies[c.body];
                    const BodyState& st = s.bodies[c.body];
                    const float scale = animated[c.body].scale;
                    V3 carried{};
                    const int16_t from = p.hangsFrom[c.body];
                    V3 mid;
                    if (from >= 0)
                    {
                        const BodyState& A = s.bodies[from];
                        const V3 a = st.x + Rotate(st.q, (c.a - b.com) * scale);
                        mid = c.box ? a : (a + (st.x + Rotate(st.q, (c.b - b.com) * scale))) * 0.5f;
                        carried = A.v + Cross(A.w, mid - A.x);
                    }
                    float speed = 0.0f;
                    V3 f = WindForce(c, b, st, scale, air, carried, params.airDensity, params.runDrag, &mid, &speed);
                    const Inverse inv = InverseOf(b, st, scale);
                    // Never more in a step than brings the shape to the air's speed (an explicit drag stays stable).
                    const float dv = Length(f) * inv.m * h;
                    if (dv > speed && dv > 0.0f)
                        f = f * (speed / dv);
                    pushes[c.body] = pushes[c.body] + f * inv.m;
                    turns[c.body] = turns[c.body] + Apply(inv.i, Cross(mid - st.x, f));
                }
            }
            // Integrate: the kinematic bodies to their pose at this step, the others by their velocities and gravity.
            for (size_t i = 0; i < n; ++i)
            {
                const Body& b = p.bodies[i];
                BodyState& st = s.bodies[i];
                st.xPrev = st.x;
                st.qPrev = st.q;
                if (!b.dynamic)
                {
                    Pose at;
                    Interpolate(s.last[i], animated[i], t, at);
                    Place(b, at, st);
                    continue;
                }
                st.v = st.v + gravity * h;
                if (blown)
                {
                    st.v = st.v + pushes[i] * h;
                    st.w = st.w + turns[i] * h;
                }
                st.x = st.x + st.v * h;
                st.q = Turn(st.q, st.w * h);
            }

            // The joints, in the file's order, params.iterations times.
            // The bodies' inverse inertias at this step's start (held through its passes).
            thread_local std::vector<Inverse> inverses;
            inverses.resize(n);
            for (size_t i = 0; i < n; ++i)
                inverses[i] = InverseOf(p.bodies[i], s.bodies[i], animated[i].scale);

            for (uint32_t pass = 0; pass < std::max(params.iterations, 1u); ++pass)
            {
            for (const Joint& j : p.joints)
            {
                BodyState& A = s.bodies[j.a];
                BodyState& B = s.bodies[j.b];
                const Body& ba = p.bodies[j.a];
                const Body& bb = p.bodies[j.b];
                const float sa = animated[j.a].scale, sb = animated[j.b].scale;
                const Inverse& ia = inverses[j.a];
                const Inverse& ib = inverses[j.b];
                if (ia.m <= 0.0f && ib.m <= 0.0f)
                    continue;
                // The springs and the angular limits on the first pass, the anchors on every pass.
                const bool springs = pass == 0 && params.restSpring > 0.0f;

                const Q fa = pass ? Q{} : Mul(A.q, j.frameA), fb = pass ? Q{} : Mul(B.q, j.frameB);
                if (pass)
                {
                }
                else if (j.kind == Kind::Weld)
                {
                    if (!(j.angularHz > 0.0f))
                        Angular(A, ia, B, ib, RotationVector(Mul(fa, Conj(fb))), 0.0f);
                    else if (springs)
                        Angular(A, ia, B, ib, SmallRotation(Mul(fa, Conj(fb))), Soft(j.angularHz * params.restSpring, h));
                }
                else if (j.kind == Kind::Shoulder || j.kind == Kind::Hinge)
                {
                    const V3 za = Rotate(fa, {0, 0, 1}), zb = Rotate(fb, {0, 0, 1});
                    const float c = std::clamp(Dot(za, zb), -1.0f, 1.0f);
                    if (j.kind == Kind::Hinge)
                    {
                        // The hinge's axis (its frames' z, a choice) held together.
                        if (c < 0.9999999f)
                            Angular(A, ia, B, ib, Unit(Cross(zb, za)) * std::acos(c), 0.0f);
                    }
                    else if (c < j.cosCone)
                    {
                        Angular(A, ia, B, ib, Unit(Cross(zb, za)) * (std::acos(c) - j.cone), 0.0f);
                    }
                    // The twist (or the hinge's angle) about the axes' mean, from A's x to B's x.
                    const bool turned = j.kind == Kind::Hinge ? c < 0.9999999f : c < j.cosCone;
                    const Q fa2 = turned ? Mul(A.q, j.frameA) : fa, fb2 = turned ? Mul(B.q, j.frameB) : fb;
                    const V3 axis = Unit(Rotate(fa2, {0, 0, 1}) + Rotate(fb2, {0, 0, 1}));
                    V3 xa = Rotate(fa2, {1, 0, 0}), xb = Rotate(fb2, {1, 0, 0});
                    xa = Unit(xa - axis * Dot(xa, axis));
                    xb = Unit(xb - axis * Dot(xb, axis));
                    const bool limited = j.kind == Kind::Shoulder || j.limited;
                    const float twist = limited ? std::atan2(Dot(Cross(xa, xb), axis), Dot(xa, xb)) : 0.0f;
                    const float lo = j.kind == Kind::Hinge ? j.hingeLo : j.twistLo, hi = j.kind == Kind::Hinge ? j.hingeHi : j.twistHi;
                    if (!params.twistLimits && j.kind == Kind::Shoulder)
                    {
                    }
                    else if (limited && twist < lo)
                        Angular(A, ia, B, ib, axis * (lo - twist), 0.0f);
                    else if (limited && twist > hi)
                        Angular(A, ia, B, ib, axis * (hi - twist), 0.0f);
                    // The spring toward the modelled pose (the joint's motor numbers).
                    if (j.angularHz > 0.0f && springs)
                    {
                        const bool limitedNow = limited && (twist < lo || twist > hi);
                        const V3 r = SmallRotation(turned || limitedNow ? Mul(Mul(A.q, j.frameA), Conj(Mul(B.q, j.frameB))) : Mul(fa2, Conj(fb2)));
                        Angular(A, ia, B, ib, r, Soft(j.angularHz * params.restSpring, h));
                    }
                }

                // The anchors.
                const V3 rA = Rotate(A.q, (j.anchorA - ba.com) * sa), rB = Rotate(B.q, (j.anchorB - bb.com) * sb);
                const V3 d = (B.x + rB) - (A.x + rA);
                if (j.kind == Kind::Distance)
                {
                    const float l = Length(d), want = j.length * sa;
                    if (l > 1e-6f)
                        Positional(A, ia, B, ib, rA, rB, d * ((l - want) / l), 0.0f);
                }
                else
                {
                    Positional(A, ia, B, ib, rA, rB, d, j.kind == Kind::Weld && j.linearHz > 0.0f ? Soft(j.linearHz, h) : 0.0f);
                }
            }

            // The contacts, after the joints of the last pass (once a step, as XPBD's substeps): the
            // pairs of the rig, then the moving shapes off the obstacles.
            if (collide && pass + 1 == std::max(params.iterations, 1u))
            {
                for (const auto& [i, k] : p.pairs)
                {
                    const CollisionShape& ci = p.shapes[i];
                    const CollisionShape& ck = p.shapes[k];
                    BodyState& A = s.bodies[ci.body];
                    BodyState& B = s.bodies[ck.body];
                    s.contacts += Separate(A, inverses[ci.body], PlaceShape(ci, p.bodies[ci.body], A, animated[ci.body].scale), B,
                                           inverses[ck.body], PlaceShape(ck, p.bodies[ck.body], B, animated[ck.body].scale));
                }
                for (const uint16_t i : p.movingShapes)
                {
                    const CollisionShape& c = p.shapes[i];
                    BodyState& B = s.bodies[c.body];
                    Placed placed = PlaceShape(c, p.bodies[c.body], B, animated[c.body].scale);
                    for (const Placed& o : placedObstacles)
                    {
                        BodyState still = kStill;
                        if (Separate(still, kFixed, o, B, inverses[c.body], placed))
                        {
                            ++s.contacts;
                            placed = PlaceShape(c, p.bodies[c.body], B, animated[c.body].scale);
                        }
                    }
                }
            }
            }

            // Velocities from the positions (the following bodies' too: the damping below takes them).
            for (size_t i = 0; i < n; ++i)
            {
                BodyState& st = s.bodies[i];
                st.v = (st.x - st.xPrev) * (1.0f / h);
                st.w = SmallRotation(Mul(st.q, Conj(st.qPrev))) * (1.0f / h); // a step's turn: small
            }

            // The damping (params.damping a second): a moving body's motion against its joint's other body's (A's
            // rigid motion carried to B's centre), never against the world's: damping against the world is a wind of
            // the character's own speed (at 7 yd/s and 1/s, the bench's pendant of 180940 held 33 degrees back, as
            // modelled, all along a run: a pose following its bone, not a weight).
            if (damp > 0.0f || params.bodyDamping > 0.0f)
            {
                for (const Joint& j : p.joints)
                {
                    const Body& bb = p.bodies[j.b];
                    if (!bb.dynamic)
                        continue;
                    const BodyState& A = s.bodies[j.a];
                    BodyState& B = s.bodies[j.b];
                    const V3 carried = A.v + Cross(A.w, B.x - A.x);
                    const float linear = std::min(1.0f, damp + params.bodyDamping * bb.linearDamping * h);
                    const float angular = std::min(1.0f, damp + params.bodyDamping * bb.angularDamping * h);
                    B.v = B.v - (B.v - carried) * linear;
                    B.w = B.w - (B.w - A.w) * angular;
                }
            }

            // The springs' damping ratios, on the relative angular velocities (2 zeta omega h a step).
            for (const Joint& j : p.joints)
            {
                if (!(j.angularHz > 0.0f) || !(j.angularDamping > 0.0f) || params.restSpring <= 0.0f)
                    continue;
                BodyState& A = s.bodies[j.a];
                BodyState& B = s.bodies[j.b];
                const Inverse ia = InverseOf(p.bodies[j.a], A, animated[j.a].scale), ib = InverseOf(p.bodies[j.b], B, animated[j.b].scale);
                DampAngular(A, ia, B, ib, 2.0f * j.angularDamping * 2.0f * kPi * j.angularHz * params.restSpring * h);
            }
        }

        s.last.assign(animated, animated + n);
        s.obstacles.assign(obstacles, obstacles + obstacleCount);
        return steps;
    }
}
