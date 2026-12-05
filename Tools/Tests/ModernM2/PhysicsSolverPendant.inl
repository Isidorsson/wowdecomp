// SPDX-License-Identifier: GPL-3.0-or-later
// The physics solver test's made-up pendant: integration, joints, motors, collisions and the wind on a shoulder joint.

#pragma once

    void MadeUp()
    {
        physics::Prepared p;
        const char* why = physics::Prepare(Pendant(), 2, false, p);
        Check(!why && p.dynamicBodies == 1 && p.joints.size() == 1, std::string("a pendant prepared: ") + (why ? why : "1 moving body, 1 joint"));
        Check(std::fabs(p.bodies[1].com.z + 0.325f) < 0.01f, "its centre of mass half way down its capsule");

        physics::Params params = Tuned();
        std::vector<Pose> animated;
        physics::State s;
        Carry(p, {}, {}, animated);
        physics::Reset(p, s, animated.data());
        for (int f = 0; f < 120; ++f)
            physics::Advance(p, s, animated.data(), 1.0f / 60.0f, params);
        const V3 bottom = At(p, s, animated.data(), 1, {0, 0.4f, -0.6f});
        Check(Len(Sub(bottom, {0, 0.4f, -0.6f})) < 0.01f, "hanging straight down it stays still (2 s)");

        // The anchor speeds up along +x for half a second: the pendant trails behind it (toward -x).
        float x = 0.0f, v = 0.0f, worstGap = 0.0f, worstSwing = 0.0f, trail = 0.0f;
        for (int f = 0; f < 30; ++f)
        {
            v += 20.0f / 60.0f;
            x += v / 60.0f;
            Carry(p, {x, 0, 0}, {}, animated);
            physics::Advance(p, s, animated.data(), 1.0f / 60.0f, params);
            worstGap = std::max(worstGap, WorstGap(p, s, animated.data()));
            worstSwing = std::max(worstSwing, Swing(p, s, animated.data()));
            trail = At(p, s, animated.data(), 1, {0, 0.4f, -0.6f}).x - x;
        }
        Check(trail < -0.05f, "speeding up, the pendant trails behind its anchor (" + std::to_string(trail) + " yd)");
        Check(worstGap < 0.002f, "the joint holds while the anchor speeds up (gap " + std::to_string(worstGap) + " yd)");
        Check(worstSwing < 47.0f, "the swing keeps to the 45-degree cone (" + std::to_string(worstSwing) + ")");

        // Stopped dead: it swings past the vertical, then settles.
        float ahead = -1.0f;
        for (int f = 0; f < 60; ++f)
        {
            Carry(p, {x, 0, 0}, {}, animated);
            physics::Advance(p, s, animated.data(), 1.0f / 60.0f, params);
            ahead = std::max(ahead, At(p, s, animated.data(), 1, {0, 0.4f, -0.6f}).x - x);
        }
        Check(ahead > 0.05f, "stopped dead, it swings ahead of its anchor (" + std::to_string(ahead) + " yd)");
        for (int f = 0; f < 600; ++f)
            physics::Advance(p, s, animated.data(), 1.0f / 60.0f, params);
        Check(Swing(p, s, animated.data()) < 3.0f, "ten seconds later it hangs again (" + std::to_string(Swing(p, s, animated.data())) + " degrees)");

        // A steady run: the pendant hangs as it hangs standing, swinging about the vertical (the damping takes no wind
        // from the run's speed: blown back by it, its bottom would trail 0.3 yd behind on average).
        float trailSum = 0.0f;
        for (int f = 0; f < 180; ++f)
        {
            x += 7.0f / 60.0f;
            Carry(p, {x, 0, 0}, {}, animated);
            physics::Advance(p, s, animated.data(), 1.0f / 60.0f, params);
            if (f >= 120)
                trailSum += At(p, s, animated.data(), 1, {0, 0.4f, -0.6f}).x - x;
        }
        Check(std::fabs(trailSum / 60.0f) < 0.05f, "a steady run at 7 yd/s: its bottom over the last second trails its anchor by " +
                                                       std::to_string(trailSum / 60.0f) + " yd on average (no wind)");

        // A quick half turn of the root: the twist stays within its limits, the joint holds.
        float gap = 0.0f;
        for (int f = 0; f < 20; ++f)
        {
            Carry(p, {x, 0, 0}, AboutZ(kPi * float(f + 1) / 20.0f), animated);
            physics::Advance(p, s, animated.data(), 1.0f / 60.0f, params);
            gap = std::max(gap, WorstGap(p, s, animated.data()));
        }
        Check(gap < 0.002f, "a half turn in a third of a second: the joint holds (" + std::to_string(gap) + " yd)");

        // A frame time of zero or a long frame: nothing breaks.
        physics::Advance(p, s, animated.data(), 0.0f, params);
        physics::Advance(p, s, animated.data(), 5.0f, params);
        const V3 b2 = At(p, s, animated.data(), 1, {0, 0.4f, -0.6f});
        Check(std::isfinite(b2.x) && std::isfinite(b2.y) && std::isfinite(b2.z), "a frame of 0 s and one of 5 s: still a number");

        // Without weight (BDY4 0x24 = 0): kinematic unless weightless.
        format::phys::Rig light = Pendant();
        light.bodies[1].unk1 = 0.0f;
        physics::Prepared q;
        Check(physics::Prepare(light, 2, false, q) != nullptr, "a pendant of weight 0 follows its bone (nothing to move)");
        Check(!physics::Prepare(light, 2, true, q) && q.dynamicBodies == 1, "with weightless bodies on, it moves");
    }

    /// A motor pulls in position mode only, unless asked (180940's shoulders: mode 0, 1 Hz, 0.7).
    /// The pendant with a wall: a third body following bone 0 (kinematic, joined to nothing), a capsule `gap` yards in
    /// front of the pendant's surface.
    format::phys::Rig PendantWithWall(float gap)
    {
        format::phys::Rig rig = Pendant();
        format::phys::Body wall;
        wall.type = 0;
        wall.bone = 0;
        wall.shapeIndex = 1;
        wall.shapeCount = 1;
        rig.bodies.push_back(wall);
        format::phys::Shape cap;
        cap.type = 1;
        cap.index = 1;
        cap.density = 1000.0f;
        rig.shapes.push_back(cap);
        const float x = 0.056f + 0.05f + gap;
        rig.capsules.push_back({{x, 0.3f, -0.2f}, {x, 0.5f, -0.7f}, 0.05f});
        return rig;
    }

    /// Collisions (PhysicsCollisions): the pendant stopped dead swings ahead into a wall of its rig and stays out of
    /// it; a pair crossing at rest is left out; a capsule swept through the pendant (the wearer's leg) pushes it aside.
    void Collisions()
    {
        physics::Prepared p;
        physics::Prepare(PendantWithWall(0.02f), 3, false, p);
        Check(p.shapes.size() == 2 && p.pairs.size() == 1 && p.movingShapes.size() == 1,
              "a wall on a body that follows its bone: 2 shapes, the pendant and the wall kept apart (the root joined to the pendant has no shape)");
        physics::Prepared crossing;
        physics::Prepare(PendantWithWall(-0.03f), 3, false, crossing);
        Check(crossing.pairs.empty() && crossing.restOverlaps == 1, "a wall crossing the pendant at rest: left out (the modelled look kept)");

        for (const bool on : {true, false})
        {
            physics::Params params = Tuned();
            params.collisions = on;
            std::vector<Pose> animated;
            physics::State s;
            Carry(p, {}, {}, animated);
            physics::Reset(p, s, animated.data());
            float x = 0.0f, v = 0.0f, ahead = -1.0f, deepest = 0.0f;
            for (int f = 0; f < 30; ++f)
            {
                v += 20.0f / 60.0f;
                x += v / 60.0f;
                Carry(p, {x, 0, 0}, {}, animated);
                physics::Advance(p, s, animated.data(), 1.0f / 60.0f, params);
            }
            for (int f = 0; f < 60; ++f)
            {
                Carry(p, {x, 0, 0}, {}, animated);
                physics::Advance(p, s, animated.data(), 1.0f / 60.0f, params);
                ahead = std::max(ahead, At(p, s, animated.data(), 1, {0, 0.4f, -0.6f}).x - x);
                deepest = std::max(deepest, physics::Deepest(p, s, animated.data(), nullptr, 0));
            }
            if (on)
                Check(ahead < 0.05f && deepest < 0.01f, "stopped dead before a wall, the pendant stays behind it (ahead " + std::to_string(ahead) +
                                                            " yd, at most " + std::to_string(deepest) + " yd in it)");
            else
                Check(ahead > 0.2f && deepest > 0.05f, "collisions off, it swings through the wall (ahead " + std::to_string(ahead) + " yd, " +
                                                           std::to_string(deepest) + " yd in it)");
        }

        // A leg (a capsule 0.08 thick) swept across under the pendant's root at 3 yd/s, 60 frames a second.
        physics::Prepared alone;
        physics::Prepare(Pendant(), 2, false, alone);
        physics::Params params = Tuned();
        std::vector<Pose> animated;
        physics::State s;
        Carry(alone, {}, {}, animated);
        physics::Reset(alone, s, animated.data());
        float deepest = 0.0f, moved = 0.0f;
        for (int f = 0; f < 60; ++f)
        {
            const float lx = 0.6f - 3.0f * f / 60.0f;
            const physics::Obstacle leg{{lx, 0.4f, -0.2f}, {lx, 0.4f, -0.9f}, 0.08f};
            physics::Advance(alone, s, animated.data(), 1.0f / 60.0f, params, &leg, 1);
            deepest = std::max(deepest, physics::Deepest(alone, s, animated.data(), &leg, 1));
            moved = std::max(moved, Len(Sub(At(alone, s, animated.data(), 1, {0, 0.4f, -0.6f}), {0, 0.4f, -0.6f})));
        }
        Check(deepest < 0.02f && moved > 0.1f, "a leg swept through the pendant pushes it aside (moved " + std::to_string(moved) + " yd, at most " +
                                                   std::to_string(deepest) + " yd in the leg)");
    }

    void Motors()
    {
        format::phys::Rig rig = Pendant();
        rig.shoulders[0].motorFrequencyHz = 1.0f;
        rig.shoulders[0].motorDampingRatio = 0.7f;
        physics::Prepared off, on;
        physics::Prepare(rig, 2, false, off);
        physics::Prepare(rig, 2, false, on, true);
        Check(off.joints[0].angularHz == 0.0f && on.joints[0].angularHz == 1.0f,
              "a shoulder motor in mode 0: no pull by default, 1 Hz with PhysicsIdleMotors");
        rig.shoulders[0].motorMode = 1;
        physics::Prepare(rig, 2, false, off);
        Check(off.joints[0].angularHz == 1.0f && off.joints[0].angularDamping == 0.7f,
              "a motor in position mode (1) pulls at its frequency, its torque 0 or not");
    }

    /// Every moving body's pose and velocities, bit for bit.
    bool Same(const physics::State& a, const physics::State& b)
    {
        if (a.bodies.size() != b.bodies.size())
            return false;
        return std::memcmp(a.bodies.data(), b.bodies.data(), a.bodies.size() * sizeof(physics::BodyState)) == 0;
    }

    /// The first moving body's centre about its joint's anchor: the angle (degrees) it leans toward +x from straight
    /// down, after `seconds` at 34 frames a second, standing (speed 0) or running along +x, with `wind` (yd/s, along +x).
    struct Blown
    {
        float angle = 0.0f; ///< + downwind (toward +x), - against
        float swing = 0.0f; ///< its swing in the last second (degrees, max - min)
        physics::State state;
    };
    Blown Blow(const physics::Prepared& p, physics::Params params, float wind, float speed, float seconds, bool passWind = true)
    {
        std::vector<Pose> animated;
        physics::State s;
        Carry(p, {}, {}, animated);
        physics::Reset(p, s, animated.data());
        uint32_t body = 0;
        while (body < p.bodies.size() && !p.bodies[body].dynamic)
            ++body;
        const physics::Joint* joint = nullptr;
        for (const physics::Joint& j : p.joints)
            if (j.b == body && !joint)
                joint = &j;
        const float dt = 1.0f / 34.0f;
        const V3 air{wind, 0.0f, 0.0f};
        float x = 0.0f, lo = 1e9f, hi = -1e9f, angle = 0.0f;
        const int frames = int(seconds * 34.0f);
        for (int f = 0; f < frames; ++f)
        {
            x += speed * dt;
            Carry(p, {x, 0, 0}, {}, animated);
            physics::Advance(p, s, animated.data(), dt, params, nullptr, 0, passWind ? &air : nullptr);
            if (!joint)
                continue;
            const V3 anchor = At(p, s, animated.data(), joint->a, Add(p.bodies[joint->a].rest, joint->anchorA));
            const V3 d = Sub(s.bodies[body].x, anchor);
            angle = std::atan2(d.x, -d.z) * 180.0f / kPi;
            if (f >= frames - 34)
                lo = std::fmin(lo, angle), hi = std::fmax(hi, angle);
        }
        Blown out;
        out.angle = angle;
        out.swing = hi - lo;
        out.state = s;
        return out;
    }

    /// The wind on the made-up pendant (180940's pendant: a capsule 0.55 long, r 0.056, density 1468).
    void Wind()
    {
        physics::Prepared p;
        physics::Prepare(Pendant(), 2, false, p);
        Check(p.hangsFrom.size() == 2 && p.hangsFrom[1] == 0 && p.hangsFrom[0] == -1, "wind: the pendant hangs from the root (its air)");
        Check(p.shapes.size() == 1 && p.shapes[0].windFactor == 1.0f, "wind: its shape's wind factor is its SHP2 0x18 (1 by default)");
        physics::Params still = Tuned();
        physics::Params air = still;
        air.airDensity = 12.0f;
        // No wind, no run's drag: the steps validated before the wind, bit for bit, standing and running.
        for (const float speed : {0.0f, 7.0f})
        {
            const Blown a = Blow(p, still, 0.0f, speed, 3.0f, false), b = Blow(p, air, 0.0f, speed, 3.0f, true),
                        c = Blow(p, air, 0.0f, speed, 3.0f, false);
            Check(Same(a.state, b.state) && Same(a.state, c.state),
                  "wind: still air (0 yd/s, PhysicsRunDrag 0) changes nothing, bit for bit, at " + std::to_string(int(speed)) + " yd/s");
        }
        // A breeze and a gust push it downwind; more for more wind; a density of 0 is no wind.
        const Blown none = Blow(p, still, 5.0f, 0.0f, 6.0f), breeze = Blow(p, air, 5.0f, 0.0f, 6.0f), gust = Blow(p, air, 11.0f, 0.0f, 6.0f),
                    storm = Blow(p, air, 22.0f, 0.0f, 6.0f);
        std::printf("     wind on the pendant (PhysicsAirDensity %.0f): %.1f deg at 5 yd/s, %.1f at 11, %.1f at 22 (density 0: %.1f)\n",
                    air.airDensity, breeze.angle, gust.angle, storm.angle, none.angle);
        Check(std::fabs(none.angle) < 0.01f, "wind: no density, no push");
        Check(breeze.angle > 1.0f && gust.angle > breeze.angle && storm.angle > gust.angle && storm.angle <= 46.0f,
              "wind: pushed downwind, more as it blows harder, held by its cone (" + std::to_string(breeze.angle) + ", " +
                  std::to_string(gust.angle) + ", " + std::to_string(storm.angle) + " deg)");
        // Against the run: with PhysicsRunDrag 0 the air goes with the root (no trail); with 1 the world's still air
        // pulls it back (the drag factor).
        physics::Params drag = air;
        drag.runDrag = 1.0f;
        const Blown run0 = Blow(p, air, 0.0f, 7.0f, 4.0f), run1 = Blow(p, drag, 0.0f, 7.0f, 4.0f), base = Blow(p, still, 0.0f, 7.0f, 4.0f);
        std::printf("     running at 7 yd/s: %.1f deg (PhysicsRunDrag 0), %.1f (1), %.1f before the wind\n", run0.angle, run1.angle,
                    base.angle);
        Check(std::fabs(run0.angle - base.angle) < 0.01f, "wind: PhysicsRunDrag 0: a run trails as before the wind");
        Check(run1.angle < base.angle - 1.0f, "wind: PhysicsRunDrag 1: the run's air pulls it back (" + std::to_string(run1.angle) + " deg)");
        // A storm on a light body: stable, every pose a number.
        physics::Params hard = air;
        hard.airDensity = 100.0f;
        const Blown wild = Blow(p, hard, 60.0f, 0.0f, 4.0f);
        Check(std::isfinite(wild.angle) && std::isfinite(wild.state.bodies[1].x.x) && wild.angle <= 55.0f,
              "wind: 60 yd/s at density 100: every pose a number, within 10 degrees of its 45-degree cone (" + std::to_string(wild.angle) + " deg)");
    }
