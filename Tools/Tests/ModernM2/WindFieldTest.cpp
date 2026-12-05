// SPDX-License-Identifier: GPL-3.0-or-later
// The wind field (wind/Field.hpp) without the client: a WindSettings row walked through time stays within its
// variances, moves no faster than its steps, reaches its range, is the same for a seed; the travelling gusts.

#include "Engine/Source/Model2/ModernM2/wind/Field.hpp"

#include <cmath>
#include <cstdio>
#include <string>

using namespace ModernM2;

namespace
{
    int g_checks = 0, g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        ++g_checks;
        if (!ok)
            ++g_failures;
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    }

    /// WindSettings.db2 12.1.7 row 136 (a light wind): BaseDir 10 10 0, VarianceDir 4 4 0.5, MaxStepDir 0.01 0.01 0.05,
    /// BaseMag 2, over 0.8, under 1.4, MaxStepMag 0.08.
    wind::Settings Row136()
    {
        wind::Settings s;
        s.id = 136;
        s.baseDir[0] = 10.0f, s.baseDir[1] = 10.0f, s.baseDir[2] = 0.0f;
        s.varianceDir[0] = 4.0f, s.varianceDir[1] = 4.0f, s.varianceDir[2] = 0.5f;
        s.maxStepDir[0] = 0.01f, s.maxStepDir[1] = 0.01f, s.maxStepDir[2] = 0.05f;
        s.baseMag = 2.0f, s.varianceMagOver = 0.8f, s.varianceMagUnder = 1.4f, s.maxStepMag = 0.08f;
        return s;
    }

    void Walk(const wind::Settings& row, const char* name)
    {
        wind::Field f(1234);
        f.Use(row);
        float d[3], v = 0.0f;
        f.Now(d, v);
        Check(std::fabs(v - row.baseMag) < 1e-5f, std::string(name) + ": starts at its BaseMag");
        float lo = 1e9f, hi = -1e9f, worstStep = 0.0f, prev = v;
        bool unit = true, inside = true;
        const float dt = 1.0f / 30.0f;
        for (int i = 0; i < 30 * 600; ++i) // ten minutes
        {
            f.Step(dt);
            f.Now(d, v);
            lo = std::fmin(lo, v), hi = std::fmax(hi, v);
            worstStep = std::fmax(worstStep, std::fabs(v - prev) / dt);
            prev = v;
            const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            unit = unit && std::fabs(l - 1.0f) < 1e-4f;
            inside = inside && v >= f.Min() - 1e-4f && v <= f.Max() + 1e-4f;
        }
        std::printf("     %s over ten minutes: %.2f to %.2f yd/s (range %.2f to %.2f), fastest change %.3f a second (step %.3f)\n", name, lo,
                    hi, f.Min(), f.Max(), worstStep, row.maxStepMag);
        Check(inside, std::string(name) + ": its speed stays within BaseMag - under .. BaseMag + over");
        Check(worstStep <= row.maxStepMag * 1.001f + 1e-4f, std::string(name) + ": its speed changes by MaxStepMag a second at most");
        Check(unit, std::string(name) + ": its direction is a unit vector");
        Check(hi - lo > 0.5f * (f.Max() - f.Min()), std::string(name) + ": its gusts cover most of its range in ten minutes");
        // The same seed, the same wind.
        wind::Field a(99), b(99);
        a.Use(row), b.Use(row);
        for (int i = 0; i < 1000; ++i)
            a.Step(0.05f), b.Step(0.05f);
        float da[3], db[3], va, vb;
        a.Now(da, va), b.Now(db, vb);
        Check(va == vb && da[0] == db[0] && da[1] == db[1] && da[2] == db[2], std::string(name) + ": a seed walks the same wind");
    }
}

int main()
{
    const wind::Settings breeze = wind::Breeze();
    Check(breeze.id == 0 && breeze.baseDir[1] == 1.0f && breeze.baseMag == 5.0f && breeze.varianceMagOver == 6.0f &&
              breeze.varianceMagUnder == 5.0f && breeze.maxStepMag == 1.0f,
          "the built-in breeze is row 1's numbers (BaseDir 0 1 0, BaseMag 5, over 6, under 5, step 1)");
    Walk(breeze, "row 1 (the built-in breeze)");
    Walk(Row136(), "row 136");

    // A row of no direction (row 18: all zero) is no wind.
    wind::Field still;
    still.Use(wind::Settings{});
    still.Step(1.0f);
    float d[3], v = 1.0f;
    still.Now(d, v);
    Check(v == 0.0f && d[0] == 0.0f && d[1] == 0.0f && d[2] == 0.0f, "a row of zeros (18) is still air");

    // A change of row goes on from where the wind is (no jump).
    wind::Field f(7);
    f.Use(breeze);
    for (int i = 0; i < 300; ++i)
        f.Step(0.1f);
    float before = 0.0f, after = 0.0f, dd[3];
    f.Now(dd, before);
    f.Use(Row136());
    f.Step(0.1f);
    f.Now(dd, after);
    Check(std::fabs(after - before) <= 0.08f * 0.1f + 1e-4f, "a new row: the speed walks on from where it was (no jump)");

    // The travelling gusts: within 1 +- wave, about 1 on average, carried along the wind at its speed.
    const float dir[3] = {1.0f, 0.0f, 0.0f};
    float lo = 9.0f, hi = -9.0f;
    double sum = 0.0;
    for (int i = 0; i < 20000; ++i)
    {
        const float k = wind::GustAt(dir, 5.0f, 0.0, i * 0.37, 0.0, 0.0, 0.3f, 24.0f);
        lo = std::fmin(lo, k), hi = std::fmax(hi, k), sum += k;
    }
    std::printf("     travelling gusts (wave 0.3): %.3f to %.3f, %.3f on average\n", lo, hi, sum / 20000.0);
    Check(lo >= 0.7f - 1e-4f && hi <= 1.3f + 1e-4f && std::fabs(sum / 20000.0 - 1.0) < 0.05, "the gusts stay within 1 +- their wave");
    const float here = wind::GustAt(dir, 5.0f, 0.0, 100.0, 7.0, 0.0, 0.3f, 24.0f);
    const float there = wind::GustAt(dir, 5.0f, 3.0, 115.0, 7.0, 0.0, 0.3f, 24.0f);
    Check(std::fabs(here - there) < 1e-4f, "a gust crosses the world at the wind's speed (15 yd downwind 3 s later at 5 yd/s)");
    Check(wind::GustAt(dir, 5.0f, 0.0, 100.0, 7.0, 0.0, 0.0f, 24.0f) == 1.0f, "no wave: the zone's wind everywhere");

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
