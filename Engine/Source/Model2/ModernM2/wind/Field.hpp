// SPDX-License-Identifier: GPL-3.0-or-later
// The wind field (wind/Wind.hpp): one retail WindSettings row walked through time, device-free and
// client-free (tested in tests/WindFieldTest.cpp).
//
// WindSettings.db2 (12.1.7, 16 rows) names its fields and nothing else: BaseDir[3], VarianceDir[3],
// MaxStepDir[3], BaseMag, VarianceMagOver, VarianceMagUnder, MaxStepMag, Frequency, Duration, Flags. No retail binary
// is read: how they combine is chosen from their names and values, and named so here:
//   - the direction is a vector, not a unit one (rows give (-1, 10, 0), (13.5, 10, 5.5)), each of its components
//     wandering within BaseDir +- VarianceDir (rows: 6, 9.5, 0.5), toward a target drawn there, by at most
//     MaxStepDir a second (0.025 to 0.5); the air goes along the normalised vector;
//   - the speed wanders within BaseMag - VarianceMagUnder .. BaseMag + VarianceMagOver (row 1: 0 to 11; row 136: 0.6
//     to 3.4), toward a target drawn there, by at most MaxStepMag a second (0.08 to 1): the gusts;
//   - BaseMag is read as yards a second times WindSpeedScale (chosen: retail's unit is not known);
//   - Frequency and Duration (0 in 15 rows, Duration 1 in row 130) and Flags (32 in row 20) are not used.
// The wind at a point (Sample) adds travelling gusts: the speed times 1 + gustWave x a smooth noise of (distance
// along the wind - speed x time) / wavelength, so that a gust crosses a field at the wind's speed (chosen; retail's
// grass, detaildoodad.bls, sways by a phase of each instance and a strength of its constants, not by such a wave).

#pragma once

#include <cstdint>

namespace ModernM2::wind
{
    /// A WindSettings row.
    struct Settings
    {
        uint32_t id = 0;
        float baseDir[3] = {};
        float varianceDir[3] = {};
        float maxStepDir[3] = {};
        float baseMag = 0.0f;
        float varianceMagOver = 0.0f;
        float varianceMagUnder = 0.0f;
        float maxStepMag = 0.0f;
        float frequency = 0.0f;
        float duration = 0.0f;
        uint32_t flags = 0;
    };

    /// The built-in breeze while WindSettings.db2 is not deployed: row 1's numbers (12.1.7: BaseDir 0 1 0, VarianceDir
    /// 0.1 0.25 0.05, MaxStepDir 0.05 each, BaseMag 5, over 6, under 5, MaxStepMag 1), id 0. Chosen as the default
    /// row (not confirmed: what retail blows where an area and its weather name no row).
    Settings Breeze();

    /// The walk of one row. Deterministic for a seed.
    class Field
    {
    public:
        explicit Field(uint32_t seed = 0x5EEDu) : m_rng(seed ? seed : 1u) {}

        /// The row the walk goes on with, from where it is (no jump: the new targets are reached at the new steps).
        void Use(const Settings& s);
        const Settings& Row() const { return m_row; }

        /// Advances `dt` seconds (cut to 1 s).
        void Step(float dt);

        /// Where the air goes (unit; 0 when the vector is 0) and how fast, before any scale.
        void Now(float (&direction)[3], float& speed) const;
        float Min() const;
        float Max() const;
        float Time() const { return float(m_time); }

    private:
        float Draw(float lo, float hi);
        Settings m_row;
        float m_dir[3] = {};
        float m_dirTarget[3] = {};
        float m_mag = 0.0f;
        float m_magTarget = 0.0f;
        bool m_started = false;
        double m_time = 0.0;
        uint32_t m_rng;
    };

    /// A smooth noise of one variable, -1 .. 1 (value noise on whole numbers, smoothstep between).
    float Noise(double s);

    /// The speed's multiple at a world point for travelling gusts: 1 + wave x Noise((p . d - speed t) / wavelength),
    /// never below 0. `d` the unit direction.
    float GustAt(const float (&d)[3], float speed, double time, double x, double y, double z, float wave, float wavelength);
}
