// SPDX-License-Identifier: GPL-3.0-or-later
// The physics solver test's model files: the capes, the chains and the creatures read from the folders given, run with turns, stops, legs and wind.

#pragma once

    std::vector<uint8_t> Pfdc(const std::filesystem::path& file, uint32_t& bones)
    {
        std::ifstream in(file, std::ios::binary);
        std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        size_t at = 0;
        std::vector<uint8_t> out;
        while (at + 8 <= d.size())
        {
            uint32_t size;
            std::memcpy(&size, d.data() + at + 4, 4);
            if (!std::memcmp(d.data() + at, "MD21", 4))
                std::memcpy(&bones, d.data() + at + 8 + 0x2C, 4);
            if (!std::memcmp(d.data() + at, "PFDC", 4))
                out.assign(d.begin() + at + 8, d.begin() + at + 8 + size);
            at += 8 + size_t(size);
        }
        return out;
    }

    /// WXL_PHYS_PROBE: a cape's first moving body's swing (its limb against its modelled direction, degrees) after a run
    /// stops dead and through a quarter turn, at 34 frames a second (2 050 frames a minute were seen in play), under the
    /// solver's numbers (WXL_PHYS_SPRING, WXL_PHYS_DAMP, WXL_PHYS_HZ, WXL_PHYS_ITER).
    void Probe(const std::filesystem::path& file, const char* name)
    {
        uint32_t bones = 0;
        const std::vector<uint8_t> bytes = Pfdc(file, bones);
        format::phys::Rig rig;
        physics::Prepared p;
        if (bytes.empty() || format::phys::Read(bytes, rig) || physics::Prepare(rig, bones, false, p, std::getenv("WXL_PHYS_MOTORS") != nullptr))
            return;
        physics::Params params = Tuned();
        if (const char* v = std::getenv("WXL_PHYS_SPRING"))
            params.restSpring = float(std::atof(v));
        if (const char* v = std::getenv("WXL_PHYS_DAMP"))
            params.damping = float(std::atof(v));
        uint32_t body = 0;
        while (body < p.bodies.size() && !p.bodies[body].dynamic)
            ++body;
        const auto& cap = rig.capsules[rig.shapes[rig.bodies[body].shapeIndex].index];
        const V3 limb{cap.b.x - cap.a.x, cap.b.y - cap.a.y, cap.b.z - cap.a.z};
        std::vector<Pose> animated;
        physics::State s;
        Carry(p, {}, {}, animated);
        physics::Reset(p, s, animated.data());
        const float dt = 1.0f / 34.0f;
        float x = 0.0f, heading = 0.0f;
        auto angle = [&]() {
            const Pose pose = physics::PoseOf(p, s, body, animated.data());
            const V3 a = physics::Rotate(pose.rotation, limb), b = physics::Rotate(animated[body].rotation, limb);
            const float c = (a.x * b.x + a.y * b.y + a.z * b.z) / (Len(a) * Len(b));
            return std::acos(std::fmax(-1.0f, std::fmin(1.0f, c))) * 180.0f / kPi;
        };
        std::printf("probe %s spring x%.2f%s damping %.2f/s, %.0f Hz x%u: run 7 yd/s 2 s, then stop: swing (degrees) every 0.1 s:\n   ", name,
                    params.restSpring, std::getenv("WXL_PHYS_MOTORS") ? " (motors of no torque too)" : "", params.damping, params.stepHz,
                    params.iterations);
        int f = 0;
        for (; f < 68; ++f)
        {
            x += 7.0f * dt;
            Carry(p, {x, 0, 0}, {}, animated);
            physics::Advance(p, s, animated.data(), dt, params);
        }
        std::printf(" run %.1f |", angle());
        float peak = 0.0f, last = 0.0f;
        int crossings = 0;
        float prev = 0.0f;
        for (int k = 0; k < 102; ++k)
        {
            Carry(p, {x, 0, 0}, {}, animated);
            physics::Advance(p, s, animated.data(), dt, params);
            const Pose pose = physics::PoseOf(p, s, body, animated.data());
            const V3 a = physics::Rotate(pose.rotation, limb);
            // Signed along the run: ahead (+) or behind (-) of its modelled direction.
            const V3 b = physics::Rotate(animated[body].rotation, limb);
            const float signedX = (a.x / Len(a) - b.x / Len(b));
            if (k && ((signedX > 0) != (prev > 0)))
                ++crossings;
            prev = signedX;
            last = angle();
            peak = std::fmax(peak, last);
            if (k % 3 == 2)
                std::printf(" %.1f", last);
        }
        std::printf("\n    after the stop: peak %.1f degrees, %d crossings of its pose in 3 s, %.1f at 3 s\n", peak, crossings, last);
        // A quarter turn in 0.3 s at 7 yd/s.
        Carry(p, {x, 0, 0}, {}, animated);
        physics::Reset(p, s, animated.data());
        float turnPeak = 0.0f, px = x, py = 0.0f;
        for (int k = 0; k < 68; ++k)
        {
            if (k < 10)
                heading += (kPi / 2) / 10.0f;
            px += std::cos(heading) * 7.0f * dt;
            py += std::sin(heading) * 7.0f * dt;
            Carry(p, {px, py, 0}, AboutZ(heading), animated);
            physics::Advance(p, s, animated.data(), dt, params);
            turnPeak = std::fmax(turnPeak, angle());
        }
        std::printf("    quarter turn at a run: peak swing %.1f degrees\n", turnPeak);
    }

    /// After a run (the stride swaying the back) stops dead, does each moving body swing back and forth (a line) or
    /// round (a circle)? Its centre's offset across the ground, over 3 s at 34 frames a second: the ellipse's minor over
    /// major axis (0 a line, 1 a circle). Returns the roundest body's; prints each with `print` (WXL_PHYS_CIRCLE).
    float Circle(const std::filesystem::path& file, const char* name, physics::Params params, bool print)
    {
        uint32_t bones = 0;
        const std::vector<uint8_t> bytes = Pfdc(file, bones);
        format::phys::Rig rig;
        physics::Prepared p;
        if (bytes.empty() || format::phys::Read(bytes, rig) || physics::Prepare(rig, bones, false, p, false,
                std::getenv("WXL_PHYS_RATIO") ? float(std::atof(std::getenv("WXL_PHYS_RATIO"))) : physics::kMassRatio,
                std::getenv("WXL_PHYS_FLOOR") ? float(std::atof(std::getenv("WXL_PHYS_FLOOR"))) : physics::kInertiaFloor))
            return -1.0f;
        std::vector<Pose> animated;
        physics::State s;
        Carry(p, {}, {}, animated);
        physics::Reset(p, s, animated.data());
        const float dt = 1.0f / 34.0f;
        // Where each body hangs at rest: 4 s still.
        for (int f = 0; f < 136; ++f)
            physics::Advance(p, s, animated.data(), dt, params);
        std::vector<V3> rest(p.bodies.size());
        for (uint32_t b = 0; b < p.bodies.size(); ++b)
            rest[b] = s.bodies[b].x;
        // The run's stride sways the back across and bobs it (WXL_PHYS_SWAY yards across at 1.4 Hz, 0.03 yd up and
        // down at twice that; 0.05 by default): the run animation's own motion of the attachment, which a straight
        // run without it lacks.
        const float sway = std::getenv("WXL_PHYS_SWAY") ? float(std::atof(std::getenv("WXL_PHYS_SWAY"))) : 0.05f;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        for (int f = 0; f < 68; ++f)
        {
            const float t = f * dt;
            x += 7.0f * dt;
            y = sway * std::sin(2.0f * kPi * 1.4f * t);
            z = 0.03f * std::fabs(std::sin(2.0f * kPi * 1.4f * t));
            Carry(p, {x, y, z}, AboutZ(0.08f * std::sin(2.0f * kPi * 1.4f * t)), animated);
            physics::Advance(p, s, animated.data(), dt, params);
        }
        std::vector<std::vector<V3>> track(p.bodies.size());
        for (int f = 0; f < 102; ++f)
        {
            Carry(p, {x, 0, 0}, {}, animated);
            physics::Advance(p, s, animated.data(), dt, params);
            for (uint32_t b = 0; b < p.bodies.size(); ++b)
                track[b].push_back({s.bodies[b].x.x - x - rest[b].x, s.bodies[b].x.y - rest[b].y, 0});
        }
        if (print)
            std::printf("circle %s added damping %.2f/s, file damping x%.2f%s:", name, params.damping, params.bodyDamping,
                        params.twistLimits ? "" : ", no twist limits");
        float roundest = 0.0f;
        for (uint32_t b = 0; b < p.bodies.size(); ++b)
        {
            if (!p.bodies[b].dynamic)
                continue;
            double mx = 0, my = 0;
            for (const V3& o : track[b])
                mx += o.x, my += o.y;
            mx /= track[b].size(), my /= track[b].size();
            double sxx = 0, syy = 0, sxy = 0, peak = 0, settle = 0;
            for (size_t k = 0; k < track[b].size(); ++k)
            {
                const double dx = track[b][k].x - mx, dy = track[b][k].y - my;
                sxx += dx * dx, syy += dy * dy, sxy += dx * dy;
                peak = std::fmax(peak, std::sqrt(dx * dx + dy * dy));
                if (k + 17 >= track[b].size())
                    settle = std::fmax(settle, std::sqrt(dx * dx + dy * dy));
            }
            const double tr = sxx + syy, det = sxx * syy - sxy * sxy, disc = std::sqrt(std::fmax(0.0, tr * tr / 4 - det));
            const double major = tr / 2 + disc, minor = std::fmax(0.0, tr / 2 - disc);
            const float round = major > 0 ? float(std::sqrt(minor / major)) : 0.0f;
            roundest = std::fmax(roundest, round);
            if (print)
                std::printf(" body %u (bone %u): round %.2f, %.3f yd, %.3f yd in the last 0.5 s |", b, p.bodies[b].bone, round, peak, settle);
        }
        if (print)
            std::printf("\n");
        return roundest;
    }

    /// A running human's legs in a cloak's space (attached at the back, attachment 12 of humanmale (12.1.7) at
    /// (-0.186, 0, 1.616)): hips (0.03, +-0.12, 1.04), knees 0.44 below, feet 0.49 below them (the bones of keys 55 to 60
    /// at rest). The stride (made up for the test): 1.4 strides a second, the thigh 40 degrees either way, the knee folding
    /// up to 90 degrees as the leg goes back (the heel kicked up behind). `t` seconds, `phase` 0 or pi.
    void RunningLeg(float t, float phase, float side, physics::V3 place, std::vector<physics::Obstacle>& out, float radius)
    {
        const float w = 2.0f * kPi * 1.4f * t + phase;
        const float thigh = 40.0f * kPi / 180.0f * std::sin(w);
        const float knee = (15.0f + 75.0f * std::fmax(0.0f, -std::sin(w + 0.6f))) * kPi / 180.0f;
        const V3 hip{0.03f + 0.186f, side * 0.12f, 1.04f - 1.616f};
        const V3 k = Add(hip, {0.44f * std::sin(thigh), 0.05f * side, -0.44f * std::cos(thigh)});
        const V3 f = Add(k, {0.49f * std::sin(thigh - knee), 0.05f * side, -0.49f * std::cos(thigh - knee)});
        out.push_back({Add(place, hip), Add(place, k), radius});
        out.push_back({Add(place, k), Add(place, f), radius});
    }

    /// A cloak on a running human (WXL_PHYSICS_CAPES): 4 s standing, then 3 s at 7 yd/s, 34 frames a second (the
    /// rate seen in play): how deep its moving shapes go into the legs, with its collisions (and the legs, 0.09 of a
    /// leg's length: 0.084 yd) and without; and its cost a frame.
    void RunningCape(const std::filesystem::path& file, const char* name)
    {
        uint32_t bones = 0;
        const std::vector<uint8_t> bytes = Pfdc(file, bones);
        format::phys::Rig rig;
        physics::Prepared p;
        if (bytes.empty() || format::phys::Read(bytes, rig) || physics::Prepare(rig, bones, false, p))
            return;
        float deepest[2] = {}, standing[2] = {}, us[2] = {};
        for (int on = 0; on < 2; ++on)
        {
            physics::Params params = Tuned();
            params.collisions = on == 1;
            std::vector<Pose> animated;
            std::vector<physics::Obstacle> legs;
            physics::State s;
            Carry(p, {}, {}, animated);
            physics::Reset(p, s, animated.data());
            const float dt = 1.0f / 34.0f;
            float x = 0.0f;
            uint64_t ns = 0;
            for (int f = 0; f < 34 * 7; ++f)
            {
                const bool running = f >= 34 * 4;
                if (running)
                    x += 7.0f * dt;
                const float t = running ? (f - 34 * 4) * dt : 0.0f;
                legs.clear();
                RunningLeg(running ? t : 0.0f, running ? 0.0f : 0.0f, 1.0f, {x, 0, 0}, legs, 0.084f);
                RunningLeg(running ? t : 0.0f, running ? kPi : 0.0f, -1.0f, {x, 0, 0}, legs, 0.084f);
                if (!running)
                    for (auto& l : legs) // standing: legs straight down
                        l = {{l.a.x, l.a.y, l.a.z}, {l.b.x, l.b.y, l.b.z}, l.radius};
                Carry(p, {x, 0, 0}, {}, animated);
                const auto t0 = std::chrono::steady_clock::now();
                physics::Advance(p, s, animated.data(), dt, params, legs.data(), uint32_t(legs.size()));
                ns += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
                const float d = physics::Deepest(p, s, animated.data(), legs.data(), uint32_t(legs.size()));
                (running ? deepest[on] : standing[on]) = std::max(running ? deepest[on] : standing[on], d);
            }
            us[on] = float(double(ns) / 1000.0 / (34 * 7));
        }
        std::printf("     %s on a running human: its moving shapes at most %.3f yd in the legs or each other (%.3f without collisions), "
                    "%.3f standing (%.3f); %.2f us a frame of 1/34 s (%.2f without)\n",
                    name, deepest[1], deepest[0], standing[1], standing[0], us[1], us[0]);
        Check(deepest[1] < 0.03f, std::string(name) + ": running, its moving shapes stay out of the legs (" + std::to_string(deepest[1]) + " yd at most)");
        Check(standing[0] <= 0.0f || standing[1] <= standing[0], std::string(name) + ": standing, no deeper than without collisions");
    }

    /// Does a chain go round its anchor (a helicopter)? A run of 4 s at 7 yd/s, the stride swaying the back, 34 frames a
    /// second: each moving body's centre about its joint's other body, the turns its offset sweeps round its rest
    /// direction (signed, summed) and its largest tilt from it (degrees). Returns the most turns of a body.
    float Spin(const std::filesystem::path& file, physics::Params params, bool print)
    {
        uint32_t bones = 0;
        const std::vector<uint8_t> bytes = Pfdc(file, bones);
        format::phys::Rig rig;
        physics::Prepared p;
        const float ratio = std::getenv("WXL_PHYS_RATIO") ? float(std::atof(std::getenv("WXL_PHYS_RATIO"))) : physics::kMassRatio;
        if (bytes.empty() || format::phys::Read(bytes, rig) || physics::Prepare(rig, bones, false, p, std::getenv("WXL_PHYS_MOTORS") != nullptr, ratio,
                                                                                  std::getenv("WXL_PHYS_FLOOR") ? float(std::atof(std::getenv("WXL_PHYS_FLOOR"))) : physics::kInertiaFloor))
            return -1.0f;
        std::vector<Pose> animated;
        physics::State s;
        Carry(p, {}, {}, animated);
        physics::Reset(p, s, animated.data());
        // Each moving body's joint's other body, its rest offset, a direction across it.
        const size_t n = p.bodies.size();
        std::vector<int> parent(n, -1);
        for (const physics::Joint& j : p.joints)
            parent[j.b] = j.a;
        std::vector<V3> rest(n), across(n);
        std::vector<double> turns(n, 0.0), prev(n, 0.0), tilt(n, 0.0);
        std::vector<double> cone(p.joints.size(), 0.0), gap(p.joints.size(), 0.0);
        for (size_t b = 0; b < n; ++b)
        {
            if (!p.bodies[b].dynamic || parent[b] < 0)
                continue;
            const V3 d = Sub(s.bodies[b].x, s.bodies[size_t(parent[b])].x);
            const float l = Len(d);
            rest[b] = {d.x / l, d.y / l, d.z / l};
            V3 a = std::fabs(rest[b].z) < 0.9f ? V3{0, 0, 1} : V3{1, 0, 0};
            const float k = a.x * rest[b].x + a.y * rest[b].y + a.z * rest[b].z;
            a = {a.x - rest[b].x * k, a.y - rest[b].y * k, a.z - rest[b].z * k};
            const float la = Len(a);
            across[b] = {a.x / la, a.y / la, a.z / la};
        }
        const float dt = 1.0f / 34.0f;
        float x = 0.0f;
        // WXL_PHYS_SPIN_MODE: 0 the swaying run, 1 standing still, 2 a straight run.
        const int mode = std::getenv("WXL_PHYS_SPIN_MODE") ? std::atoi(std::getenv("WXL_PHYS_SPIN_MODE")) : 0;
        for (int f = 0; f < 136; ++f)
        {
            const float t = f * dt;
            x += mode == 1 ? 0.0f : 7.0f * dt;
            const float sw = mode == 0 ? 1.0f : 0.0f;
            float y = sw * 0.05f * std::sin(2.0f * kPi * 1.4f * t), z = sw * 0.03f * std::fabs(std::sin(2.0f * kPi * 1.4f * t));
            // Mode 3: the head's own bob on top of the swaying run (pitch 12 degrees and roll 6 at the stride's
            // frequency, a quarter period apart): a helmet rides the head bone, which the run animation turns.
            Q turn = AboutZ(sw * 0.08f * std::sin(2.0f * kPi * 1.4f * t));
            if (mode == 3)
            {
                const float bob = std::getenv("WXL_PHYS_BOB") ? float(std::atof(std::getenv("WXL_PHYS_BOB"))) : 1.0f;
                const float pitch = bob * 0.21f * std::sin(2.0f * kPi * 2.8f * t), roll = bob * 0.105f * std::cos(2.0f * kPi * 1.4f * t);
                const Q qp{0.0f, std::sin(pitch * 0.5f), 0.0f, std::cos(pitch * 0.5f)}, qr{std::sin(roll * 0.5f), 0.0f, 0.0f, std::cos(roll * 0.5f)};
                turn = physics::Normalize(Mul(Mul(AboutZ(0.08f * std::sin(2.0f * kPi * 1.4f * t)), qp), qr));
                y = 0.05f * std::sin(2.0f * kPi * 1.4f * t);
            }
            Carry(p, {x, y, z}, turn, animated);
            physics::Advance(p, s, animated.data(), dt, params);
            for (size_t b = 0; b < n; ++b)
            {
                if (!p.bodies[b].dynamic || parent[b] < 0)
                    continue;
                const V3 d = Sub(s.bodies[b].x, s.bodies[size_t(parent[b])].x);
                const float l = Len(d);
                const V3 u{d.x / l, d.y / l, d.z / l};
                const V3 r = rest[b], c = across[b];
                const V3 w{r.y * c.z - r.z * c.y, r.z * c.x - r.x * c.z, r.x * c.y - r.y * c.x}; // r x c
                const double cu = u.x * c.x + u.y * c.y + u.z * c.z, wu = u.x * w.x + u.y * w.y + u.z * w.z;
                const double ru = u.x * r.x + u.y * r.y + u.z * r.z;
                tilt[b] = std::fmax(tilt[b], std::acos(std::fmax(-1.0, std::fmin(1.0, ru))) * 180.0 / kPi);
                const double a = std::atan2(wu, cu);
                if (f)
                {
                    double da = a - prev[b];
                    while (da > kPi) da -= 2 * kPi;
                    while (da < -kPi) da += 2 * kPi;
                    // Only while tilted (an azimuth near the axis means nothing).
                    if (std::sqrt(cu * cu + wu * wu) > 0.2)
                        turns[b] += da;
                }
                prev[b] = a;
            }
            // Each joint's frames: the angle between their z axes (its cone) and its anchors' gap.
            for (size_t k = 0; k < p.joints.size(); ++k)
            {
                const physics::Joint& j = p.joints[k];
                const Pose pa = physics::PoseOf(p, s, j.a, animated.data()), pb = physics::PoseOf(p, s, j.b, animated.data());
                const V3 za = physics::Rotate(pa.rotation, physics::Rotate(j.frameA, {0, 0, 1}));
                const V3 zb = physics::Rotate(pb.rotation, physics::Rotate(j.frameB, {0, 0, 1}));
                cone[k] = std::fmax(cone[k], std::acos(std::fmax(-1.0f, std::fmin(1.0f, za.x * zb.x + za.y * zb.y + za.z * zb.z))) * 180.0 / kPi);
                const V3 aa = Add(pa.origin, physics::Rotate(pa.rotation, j.anchorA)), ab = Add(pb.origin, physics::Rotate(pb.rotation, j.anchorB));
                gap[k] = std::fmax(gap[k], Len(Sub(aa, ab)));
            }
        }
        if (print)
        {
            std::printf("     joints:");
            for (size_t k = 0; k < p.joints.size(); ++k)
                std::printf(" %u-%u cone %.0f (of %.0f) gap %.3f |", p.joints[k].a, p.joints[k].b, cone[k], p.joints[k].cone * 180.0 / kPi, gap[k]);
            std::printf("\n");
        }
        float most = 0.0f;
        if (print)
            std::printf("spin %s gravity %.1f, file damping x%.2f, %.0f Hz x%u:", file.filename().string().c_str(), params.gravity,
                        params.bodyDamping, params.stepHz, params.iterations);
        for (size_t b = 0; b < n; ++b)
        {
            if (!p.bodies[b].dynamic || parent[b] < 0)
                continue;
            most = std::fmax(most, float(std::fabs(turns[b]) / (2 * kPi)));
            if (print)
                std::printf(" %zu: %.1f turns, %.0f deg |", b, turns[b] / (2 * kPi), tilt[b]);
        }
        if (print)
            std::printf("\n");
        return most;
    }

    void Cape(const std::filesystem::path& file, const char* name, float tolerance = 0.01f)
    {
        uint32_t bones = 0;
        const std::vector<uint8_t> bytes = Pfdc(file, bones);
        format::phys::Rig rig;
        physics::Prepared p;
        const char* why = bytes.empty() ? "no PFDC" : format::phys::Read(bytes, rig);
        if (!why)
            why = physics::Prepare(rig, bones, false, p, false,
                                   std::getenv("WXL_PHYS_RATIO") ? float(std::atof(std::getenv("WXL_PHYS_RATIO"))) : physics::kMassRatio,
                                   std::getenv("WXL_PHYS_FLOOR") ? float(std::atof(std::getenv("WXL_PHYS_FLOOR"))) : physics::kInertiaFloor);
        Check(!why, std::string(name) + ": prepared (" + (why ? why : std::to_string(p.dynamicBodies) + " moving bodies") + ")");
        if (why)
            return;

        physics::Params params = Tuned();
        std::vector<Pose> animated;
        physics::State s;
        Carry(p, {}, {}, animated);
        physics::Reset(p, s, animated.data());
        // A run: 7 yd/s ahead with turns, a jump, a stop; 60 frames a second for 10 seconds.
        float x = 0.0f, y = 0.0f, z = 0.0f, heading = 0.0f, vz = 0.0f, worstGap = 0.0f;
        bool finite = true;
        uint64_t ns = 0;
        uint32_t steps = 0;
        for (int f = 0; f < 600; ++f)
        {
            const float t = f / 60.0f;
            const float speed = t < 7.0f ? 7.0f : 0.0f;
            heading += (std::sin(t * 1.3f) * 2.0f) / 60.0f;
            x += std::cos(heading) * speed / 60.0f;
            y += std::sin(heading) * speed / 60.0f;
            if (f == 120)
                vz = 8.0f;
            vz -= 19.29f / 60.0f;
            z = std::fmax(0.0f, z + vz / 60.0f);
            if (z == 0.0f)
                vz = 0.0f;
            Carry(p, {x, y, z}, AboutZ(heading), animated);
            const auto t0 = std::chrono::steady_clock::now();
            steps += physics::Advance(p, s, animated.data(), 1.0f / 60.0f, params);
            ns += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
            worstGap = std::max(worstGap, WorstGap(p, s, animated.data()));
            for (uint32_t b = 0; b < p.bodies.size(); ++b)
            {
                const Pose pose = physics::PoseOf(p, s, b, animated.data());
                finite = finite && std::isfinite(pose.origin.x) && std::isfinite(pose.origin.y) && std::isfinite(pose.origin.z) &&
                         std::isfinite(pose.rotation.w);
            }
        }
        Check(finite, std::string(name) + ": ten seconds of running, turning, jumping and stopping: every pose a number");
        Check(worstGap < tolerance, std::string(name) + ": every joint held within " + std::to_string(tolerance) + " yd (worst gap " +
                                        std::to_string(worstGap) + " yd)");
        std::printf("     %s: %.2f us a frame of 1/60 s (%.1f steps), %u bodies (%u moving), %zu joints\n", name, double(ns) / 1000.0 / 600.0,
                    double(steps) / 600.0, uint32_t(p.bodies.size()), p.dynamicBodies, p.joints.size());
    }

    /// A cape's first moving body in a steady wind (2, 5, 11 and 22 yd/s) under PhysicsAirDensity (WXL_PHYS_AIR, 12 by
    /// default), and the time a frame with and without it.
    void WindCape(const std::filesystem::path& file, const char* name)
    {
        uint32_t bones = 0;
        const std::vector<uint8_t> bytes = Pfdc(file, bones);
        format::phys::Rig rig;
        physics::Prepared p;
        if (bytes.empty() || format::phys::Read(bytes, rig) || physics::Prepare(rig, bones, true, p))
            return;
        physics::Params params = Tuned();
        params.airDensity = std::getenv("WXL_PHYS_AIR") ? float(std::atof(std::getenv("WXL_PHYS_AIR"))) : 12.0f;
        std::printf("     %s in the wind (density %.1f):", name, params.airDensity);
        float last = 0.0f;
        bool more = true;
        for (const float w : {2.0f, 5.0f, 11.0f, 22.0f})
        {
            const Blown b = Blow(p, params, w, 0.0f, 6.0f);
            std::printf(" %.0f yd/s %.1f deg (swing %.1f);", w, b.angle, b.swing);
            more = more && std::isfinite(b.angle);
            last = b.angle;
        }
        std::printf("\n");
        Check(more && std::isfinite(last), std::string(name) + ": in winds of 2 to 22 yd/s, every pose a number");
        const auto t0 = std::chrono::steady_clock::now();
        Blow(p, params, 5.0f, 0.0f, 10.0f);
        const auto t1 = std::chrono::steady_clock::now();
        Blow(p, Tuned(), 0.0f, 0.0f, 10.0f, false);
        const auto t2 = std::chrono::steady_clock::now();
        std::printf("     %s: %.2f us a frame in a 5 yd/s wind, %.2f without (34 frames a second)\n", name,
                    double(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count()) / 1000.0 / 340.0,
                    double(std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count()) / 1000.0 / 340.0);
    }
