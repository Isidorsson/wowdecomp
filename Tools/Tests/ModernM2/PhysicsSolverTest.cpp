// SPDX-License-Identifier: GPL-3.0-or-later
// The physics solver (physics/Solver.hpp) without the client: a made-up pendant on a shoulder joint (it hangs still,
// lags behind its anchor when the anchor speeds up, stays on its anchor, keeps to its cone and its twist), then the two
// test capes read from the folder given (180940 cape_special_revendreth_d_01.m2, 250104 cape_special_soulbinder_d_01.m2):
// a run with turns and stops, every joint held, nothing not a number, and the time a frame.

#include "Engine/Source/Model2/ModernM2/format/phys/Rig.hpp"
#include "Engine/Source/Model2/ModernM2/physics/Solver.hpp"

#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace ModernM2;
using physics::Pose;
using physics::Q;
using physics::V3;

namespace
{
    int g_checks = 0, g_failures = 0;

    /// The solver's numbers: its defaults, or WXL_PHYS_HZ and WXL_PHYS_ITER to try others.
    physics::Params Tuned()
    {
        physics::Params p;
        if (const char* hz = std::getenv("WXL_PHYS_HZ"))
            p.stepHz = float(std::atof(hz));
        if (const char* it = std::getenv("WXL_PHYS_ITER"))
            p.iterations = uint32_t(std::atoi(it));
        if (const char* m = std::getenv("WXL_PHYS_MAXSTEPS"))
            p.maxSteps = uint32_t(std::atoi(m));
        return p;
    }

    void Check(bool ok, const std::string& what)
    {
        ++g_checks;
        if (!ok)
            ++g_failures;
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    }

    constexpr float kPi = 3.14159265f;

    Q AboutZ(float a) { return {0.0f, 0.0f, std::sin(a * 0.5f), std::cos(a * 0.5f)}; }

    Q Mul(Q a, Q b)
    {
        return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
    }

    V3 Add(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    V3 Sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    float Len(V3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

    format::phys::Frame FrameAt(V3 origin)
    {
        format::phys::Frame f;
        f.x = {1, 0, 0};
        f.y = {0, -1, 0};
        f.z = {0, 0, -1}; // the limb, down
        f.origin = {origin.x, origin.y, origin.z};
        return f;
    }

    /// A root on bone 0 and a pendant on bone 1 hung at (0, 0.4, 0): a capsule 0.6 down, a shoulder joint.
    format::phys::Rig Pendant()
    {
        format::phys::Rig rig;
        rig.version = 6;
        format::phys::Body root;
        root.type = 0;
        root.bone = 0;
        format::phys::Body pendant;
        pendant.type = 1;
        pendant.bone = 1;
        pendant.position = {0.0f, 0.4f, 0.0f};
        pendant.shapeIndex = 0;
        pendant.shapeCount = 1;
        pendant.unk1 = 10.0f; // its turn damped 10 a second, its motion 1 (180940's pendants)
        pendant.drag = 1.0f;
        rig.bodies = {root, pendant};
        format::phys::Shape cap;
        cap.type = 1;
        cap.density = 1468.0f;
        rig.shapes = {cap};
        rig.capsules = {{{0, 0, -0.05f}, {0, 0, -0.6f}, 0.056f}};
        format::phys::Joint j;
        j.bodyA = 0;
        j.bodyB = 1;
        j.type = 1;
        rig.joints = {j};
        format::phys::Shoulder s;
        s.a = FrameAt({0.0f, 0.4f, 0.0f});
        s.b = FrameAt({0, 0, 0});
        s.lowerTwistAngle = -25.0f;
        s.upperTwistAngle = 25.0f;
        s.coneAngle = 45.0f;
        rig.shoulders = {s};
        return rig;
    }

    /// The world place of body b's model point p.
    V3 At(const physics::Prepared& p, const physics::State& s, const Pose* animated, uint32_t b, V3 point)
    {
        const Pose pose = physics::PoseOf(p, s, b, animated);
        const V3 local = Sub(point, p.bodies[b].rest);
        const V3 r = physics::Rotate(pose.rotation, {local.x * pose.scale, local.y * pose.scale, local.z * pose.scale});
        return Add(pose.origin, r);
    }

    /// Animated poses: every body as the root carries it (its rest place moved by `place`, turned by `turn`).
    void Carry(const physics::Prepared& p, V3 place, Q turn, std::vector<Pose>& out)
    {
        out.resize(p.bodies.size());
        for (size_t i = 0; i < p.bodies.size(); ++i)
        {
            out[i].rotation = turn;
            out[i].scale = 1.0f;
            out[i].origin = Add(place, physics::Rotate(turn, p.bodies[i].rest));
        }
    }

    /// The largest gap between a joint's two anchors.
    float WorstGap(const physics::Prepared& p, const physics::State& s, const Pose* animated)
    {
        float worst = 0.0f;
        for (const physics::Joint& j : p.joints)
        {
            const V3 a = At(p, s, animated, j.a, Add(p.bodies[j.a].rest, j.anchorA));
            const V3 b = At(p, s, animated, j.b, Add(p.bodies[j.b].rest, j.anchorB));
            worst = std::max(worst, Len(Sub(a, b)));
        }
        return worst;
    }

    /// The pendant's limb against the root's down (degrees).
    float Swing(const physics::Prepared& p, const physics::State& s, const Pose* animated)
    {
        const V3 top = At(p, s, animated, 1, {0, 0.4f, 0}), bottom = At(p, s, animated, 1, {0, 0.4f, -0.6f});
        const V3 d = Sub(bottom, top);
        const V3 down = physics::Rotate(animated[0].rotation, {0, 0, -1});
        return std::acos(std::fmax(-1.0f, std::fmin(1.0f, (d.x * down.x + d.y * down.y + d.z * down.z) / Len(d)))) * 180.0f / kPi;
    }

#include "PhysicsSolverPendant.inl"
#include "PhysicsSolverModels.inl"
}

int main(int argc, char** argv)
{
    MadeUp();
    Collisions();
    Motors();
    Wind();
    if (argc > 1 && argv[1][0])
    {
        const std::filesystem::path dir = argv[1];
        for (const char* name : {"cape_special_revendreth_d_01.m2", "cape_special_soulbinder_d_01.m2"})
            if (std::filesystem::exists(dir / name))
            {
                Cape(dir / name, name);
                RunningCape(dir / name, name);
                WindCape(dir / name, name);
                if (std::getenv("WXL_PHYS_PROBE"))
                    Probe(dir / name, name);
                if (std::getenv("WXL_PHYS_CIRCLE"))
                {
                    physics::Params params = Tuned();
                    if (const char* v = std::getenv("WXL_PHYS_DAMP"))
                        params.damping = float(std::atof(v));
                    if (const char* v = std::getenv("WXL_PHYS_BODYDAMP"))
                        params.bodyDamping = float(std::atof(v));
                    params.twistLimits = std::getenv("WXL_PHYS_NOTWIST") == nullptr;
                    Circle(dir / name, name, params, true);
                }
                // Going round after a stop: with its file's damping, every body swings in a line; with 1/s alone (fa8da6c's
                // default) the pendant of 180940 went round (0.40).
                physics::Params old;
                old.damping = 1.0f;
                old.bodyDamping = 0.0f;
                const float now = Circle(dir / name, name, physics::Params{}, false), before = Circle(dir / name, name, old, false);
                Check(now >= 0.0f && now < 0.15f, std::string(name) + ": after a run stops dead, every body swings in a line (roundest " +
                                                      std::to_string(now) + "; " + std::to_string(before) + " with 1/s alone)");
            }
    }
    // Every model with a PFDC chunk under the second folder given (the deployed creatures: Big M.O.M.M.A.'s
    // dronecallerboss, a hinge chain; the Disturbed Kelp's kelpelemental_creature) through the same run.
    // WXL_PHYS_SURVEY: the collision shapes of every model under the second folder, counted (no run; WXL_PHYS_WEIGHTLESS: as
    // PhysicsWeightless on).
    if (argc > 2 && argv[2][0] && std::filesystem::is_directory(argv[2]) && std::getenv("WXL_PHYS_SURVEY"))
    {
        uint64_t files = 0, shapes = 0, moving = 0, pairs = 0, overlaps = 0, withPairs = 0, withOverlaps = 0, boxes = 0;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(argv[2]))
        {
            std::string ext = entry.path().extension().string();
            for (char& c : ext)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            uint32_t bones = 0;
            if (!entry.is_regular_file() || ext != ".m2")
                continue;
            const std::vector<uint8_t> bytes = Pfdc(entry.path(), bones);
            format::phys::Rig rig;
            physics::Prepared p;
            if (bytes.empty() || format::phys::Read(bytes, rig) || physics::Prepare(rig, bones, std::getenv("WXL_PHYS_WEIGHTLESS") != nullptr, p))
                continue;
            ++files;
            shapes += p.shapes.size();
            moving += p.movingShapes.size();
            pairs += p.pairs.size();
            overlaps += p.restOverlaps;
            withPairs += !p.pairs.empty();
            withOverlaps += p.restOverlaps != 0;
            for (const auto& c : p.shapes)
                boxes += c.box;
        }
        std::printf("survey: %llu rigs with a moving body: %llu shapes (%llu boxes or hulls, %llu on moving bodies), %llu pairs kept apart in %llu "
                    "rigs, %llu pairs crossing at rest left out in %llu rigs\n",
                    (unsigned long long)files, (unsigned long long)shapes, (unsigned long long)boxes, (unsigned long long)moving,
                    (unsigned long long)pairs, (unsigned long long)withPairs, (unsigned long long)overlaps, (unsigned long long)withOverlaps);
        return 0;
    }
    if (argc > 2 && argv[2][0] && std::filesystem::is_directory(argv[2]))
        for (const auto& entry : std::filesystem::recursive_directory_iterator(argv[2]))
        {
            std::string ext = entry.path().extension().string();
            for (char& c : ext)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            uint32_t bones = 0;
            if (entry.is_regular_file() && ext == ".m2" && !Pfdc(entry.path(), bones).empty())
                Cape(entry.path(), entry.path().filename().string().c_str());
        }
    // A model of chains (the third argument: helm_plate_raidwarriorethereal_d_01_hu_f.m2): the same run, and
    // through a swaying run with the head's bob its chains hold their joints and do not go round.
    if (argc > 3 && argv[3][0] && std::filesystem::exists(argv[3]))
    {
        const std::filesystem::path chains = argv[3];
        // Its light links between the root and heavy ends: a jump and dead stops part them by 2 to 3 cm at most (25 cm
        // before the inertia floor).
        Cape(chains, chains.filename().string().c_str(), 0.03f);
        // The swaying run with the head's bob (mode 3): turns round its anchor of its most turning body.
        physics::Params params;
#ifdef _WIN32
        _putenv_s("WXL_PHYS_SPIN_MODE", "3");
#endif
        const float turns = Spin(chains, params, false);
        Check(turns >= 0.0f && turns < 1.0f, chains.filename().string() + ": its chains through a run with the head's bob: at most " +
                                                 std::to_string(turns) + " turns round their anchors in 4 s (a helicopter: several)");
    }
    // WXL_PHYS_SPIN=<a model file>: its chains through a swaying run (WXL_PHYS_SPIN_MODE), under WXL_PHYS_BODYDAMP,
    // WXL_PHYS_HZ, WXL_PHYS_ITER, WXL_PHYS_RATIO, WXL_PHYS_FLOOR.
    if (const char* spin = std::getenv("WXL_PHYS_SPIN"))
    {
        physics::Params params = Tuned();
        if (const char* v = std::getenv("WXL_PHYS_BODYDAMP"))
            params.bodyDamping = float(std::atof(v));
        if (const char* v = std::getenv("WXL_PHYS_G"))
            params.gravity = float(std::atof(v));
        Spin(spin, params, true);
    }
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
