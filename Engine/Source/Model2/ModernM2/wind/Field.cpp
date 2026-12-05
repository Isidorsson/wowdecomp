// SPDX-License-Identifier: GPL-3.0-or-later
// The wind field (wind/Field.hpp).

#include "Engine/Source/Model2/ModernM2/wind/Field.hpp"

#include <algorithm>
#include <cmath>

namespace ModernM2::wind
{
    Settings Breeze()
    {
        Settings s;
        s.id = 0;
        s.baseDir[1] = 1.0f;
        s.varianceDir[0] = 0.1f, s.varianceDir[1] = 0.25f, s.varianceDir[2] = 0.05f;
        s.maxStepDir[0] = s.maxStepDir[1] = s.maxStepDir[2] = 0.05f;
        s.baseMag = 5.0f;
        s.varianceMagOver = 6.0f;
        s.varianceMagUnder = 5.0f;
        s.maxStepMag = 1.0f;
        return s;
    }

    float Field::Draw(float lo, float hi)
    {
        // xorshift32: the field's own numbers (the client's are left alone).
        m_rng ^= m_rng << 13;
        m_rng ^= m_rng >> 17;
        m_rng ^= m_rng << 5;
        const float u = float(m_rng >> 8) * (1.0f / 16777216.0f);
        return lo + (hi - lo) * u;
    }

    float Field::Min() const { return std::max(0.0f, m_row.baseMag - std::fabs(m_row.varianceMagUnder)); }
    float Field::Max() const { return std::max(Min(), m_row.baseMag + std::fabs(m_row.varianceMagOver)); }

    void Field::Use(const Settings& s)
    {
        m_row = s;
        if (!m_started)
        {
            for (int k = 0; k < 3; ++k)
                m_dir[k] = s.baseDir[k];
            m_mag = std::clamp(s.baseMag, Min(), Max());
            m_started = true;
        }
        for (int k = 0; k < 3; ++k)
            m_dirTarget[k] = Draw(s.baseDir[k] - std::fabs(s.varianceDir[k]), s.baseDir[k] + std::fabs(s.varianceDir[k]));
        m_magTarget = Draw(Min(), Max());
    }

    void Field::Step(float dt)
    {
        if (!(dt > 0.0f))
            return;
        dt = std::min(dt, 1.0f);
        m_time += dt;
        if (!m_started)
            Use(m_row);
        // Each component toward its target by at most MaxStepDir a second; a new target when it is there.
        for (int k = 0; k < 3; ++k)
        {
            const float step = std::fabs(m_row.maxStepDir[k]) * dt;
            const float d = m_dirTarget[k] - m_dir[k];
            if (std::fabs(d) <= step)
            {
                m_dir[k] = m_dirTarget[k];
                m_dirTarget[k] = Draw(m_row.baseDir[k] - std::fabs(m_row.varianceDir[k]), m_row.baseDir[k] + std::fabs(m_row.varianceDir[k]));
            }
            else
            {
                m_dir[k] += d > 0.0f ? step : -step;
            }
        }
        const float step = std::fabs(m_row.maxStepMag) * dt;
        const float d = m_magTarget - m_mag;
        if (std::fabs(d) <= step)
        {
            m_mag = m_magTarget;
            m_magTarget = Draw(Min(), Max());
        }
        else
        {
            m_mag += d > 0.0f ? step : -step;
        }
    }

    void Field::Now(float (&direction)[3], float& speed) const
    {
        const float l = std::sqrt(m_dir[0] * m_dir[0] + m_dir[1] * m_dir[1] + m_dir[2] * m_dir[2]);
        if (!(l > 1e-6f))
        {
            direction[0] = direction[1] = direction[2] = 0.0f;
            speed = 0.0f;
            return;
        }
        for (int k = 0; k < 3; ++k)
            direction[k] = m_dir[k] / l;
        speed = std::max(m_mag, 0.0f);
    }

    namespace
    {
        float Lattice(int64_t i)
        {
            uint32_t h = uint32_t(i) * 0x9E3779B1u ^ uint32_t(i >> 32) * 0x85EBCA77u;
            h ^= h >> 15;
            h *= 0x2C1B3C6Du;
            h ^= h >> 12;
            h *= 0x297A2D39u;
            h ^= h >> 15;
            return float(h >> 8) * (2.0f / 16777216.0f) - 1.0f;
        }
    }

    float Noise(double s)
    {
        const double f = std::floor(s);
        const float t = float(s - f);
        const float w = t * t * (3.0f - 2.0f * t);
        const int64_t i = int64_t(f);
        return Lattice(i) + (Lattice(i + 1) - Lattice(i)) * w;
    }

    float GustAt(const float (&d)[3], float speed, double time, double x, double y, double z, float wave, float wavelength)
    {
        if (!(wave > 0.0f) || !(wavelength > 0.0f))
            return 1.0f;
        const double along = x * d[0] + y * d[1] + z * d[2];
        return std::max(0.0f, 1.0f + wave * Noise((along - double(speed) * time) / double(wavelength)));
    }
}
