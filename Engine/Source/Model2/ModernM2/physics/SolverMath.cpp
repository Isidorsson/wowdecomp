// SPDX-License-Identifier: GPL-3.0-or-later
// The solver's arithmetic (physics/SolverInternal.hpp): quaternions, 3 x 3 tensors, a body placed at a pose.

#include "Engine/Source/Model2/ModernM2/physics/SolverInternal.hpp"

#include <cmath>

namespace ModernM2::physics::detail
{
    Q Mul(Q a, Q b)
    {
        return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
    }
    Q Conj(Q q) { return {-q.x, -q.y, -q.z, q.w}; }

    /// q turned by the small rotation vector r: q + 0.5 (r, 0) q, normalised.
    Q Turn(Q q, V3 r)
    {
        // Past a tenth of a radian, the exact turn: a light link whose anchor lies far from its centre (a helmet's
        // chain) takes corrections of tens of degrees, which the first-order form shortens on
        // normalising, leaving its joints apart.
        const float a2 = r.x * r.x + r.y * r.y + r.z * r.z;
        if (a2 > 0.01f)
        {
            const float a = std::sqrt(a2), s = std::sin(a * 0.5f) / a;
            return Normalize(Mul({r.x * s, r.y * s, r.z * s, std::cos(a * 0.5f)}, q));
        }
        const Q d = Mul({r.x, r.y, r.z, 0.0f}, q);
        return Normalize({q.x + 0.5f * d.x, q.y + 0.5f * d.y, q.z + 0.5f * d.z, q.w + 0.5f * d.w});
    }

    /// The rotation vector of q (axis times angle), the shorter way.
    V3 RotationVector(Q q)
    {
        if (q.w < 0.0f)
            q = {-q.x, -q.y, -q.z, -q.w};
        const V3 v{q.x, q.y, q.z};
        const float s = Length(v);
        if (s < 1e-9f)
            return v * 2.0f;
        return v * (2.0f * std::atan2(s, q.w) / s);
    }

    /// The rotation vector of q for a small turn (2 v, the shorter way): a spring's pull, where the angle's last
    /// digits do not matter.
    V3 SmallRotation(Q q)
    {
        const float k = q.w < 0.0f ? -2.0f : 2.0f;
        return {q.x * k, q.y * k, q.z * k};
    }

    M3 Add(M3 a, const M3& b)
    {
        for (int i = 0; i < 9; ++i)
            a.m[i] += b.m[i];
        return a;
    }
    V3 Apply(const float* m, V3 v)
    {
        return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[3] * v.x + m[4] * v.y + m[5] * v.z, m[6] * v.x + m[7] * v.y + m[8] * v.z};
    }
    /// I = a Id + b u u^T.
    M3 AxisTensor(float a, float b, V3 u)
    {
        M3 t;
        const float c[3] = {u.x, u.y, u.z};
        for (int r = 0; r < 3; ++r)
            for (int k = 0; k < 3; ++k)
                t.m[r * 3 + k] = (r == k ? a : 0.0f) + b * c[r] * c[k];
        return t;
    }
    /// Parallel axes: m (|d|^2 Id - d d^T).
    M3 Shift(float mass, V3 d) { return AxisTensor(mass * Dot(d, d), -mass, d); }
    bool Invert(const M3& a, float* out)
    {
        const float* m = a.m;
        const float c0 = m[4] * m[8] - m[5] * m[7], c1 = m[5] * m[6] - m[3] * m[8], c2 = m[3] * m[7] - m[4] * m[6];
        const float det = m[0] * c0 + m[1] * c1 + m[2] * c2;
        if (!(std::fabs(det) > 1e-30f))
            return false;
        const float i = 1.0f / det;
        out[0] = c0 * i, out[1] = (m[2] * m[7] - m[1] * m[8]) * i, out[2] = (m[1] * m[5] - m[2] * m[4]) * i;
        out[3] = c1 * i, out[4] = (m[0] * m[8] - m[2] * m[6]) * i, out[5] = (m[2] * m[3] - m[0] * m[5]) * i;
        out[6] = c2 * i, out[7] = (m[1] * m[6] - m[0] * m[7]) * i, out[8] = (m[0] * m[4] - m[1] * m[3]) * i;
        return true;
    }

    void Interpolate(const Pose& a, const Pose& b, float t, Pose& out)
    {
        out.origin = a.origin + (b.origin - a.origin) * t;
        // A frame's turn is small: the normalised blend .
        Q b2 = b.rotation;
        if (a.rotation.x * b2.x + a.rotation.y * b2.y + a.rotation.z * b2.z + a.rotation.w * b2.w < 0.0f)
            b2 = {-b2.x, -b2.y, -b2.z, -b2.w};
        out.rotation = Normalize({a.rotation.x + (b2.x - a.rotation.x) * t, a.rotation.y + (b2.y - a.rotation.y) * t,
                                  a.rotation.z + (b2.z - a.rotation.z) * t, a.rotation.w + (b2.w - a.rotation.w) * t});
        out.scale = a.scale + (b.scale - a.scale) * t;
    }

    void Place(const Body& b, const Pose& pose, BodyState& s)
    {
        s.q = pose.rotation;
        s.x = pose.origin + Rotate(pose.rotation, b.com * pose.scale);
    }
}

namespace ModernM2::physics
{
    using namespace detail;

    V3 Rotate(const Q& q, const V3& v)
    {
        // v + 2 w (u x v) + 2 u x (u x v)
        const V3 u{q.x, q.y, q.z};
        const V3 t = Cross(u, v) * 2.0f;
        return v + t * q.w + Cross(u, t);
    }

    Q Normalize(Q q)
    {
        const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        if (!(l > 1e-12f))
            return {};
        const float i = 1.0f / l;
        return {q.x * i, q.y * i, q.z * i, q.w * i};
    }

    /// The rotation whose columns are the given axes (orthonormalised first).
    Q FromAxes(V3 x, V3 y, V3 z)
    {
        z = Unit(z);
        x = Unit(x - z * Dot(x, z));
        y = Cross(z, x);
        if (Length(x) < 0.5f)
            return {};
        // Row-major m[r][c], columns x, y, z.
        const float m00 = x.x, m01 = y.x, m02 = z.x, m10 = x.y, m11 = y.y, m12 = z.y, m20 = x.z, m21 = y.z, m22 = z.z;
        const float tr = m00 + m11 + m22;
        Q q;
        if (tr > 0.0f)
        {
            const float s = std::sqrt(tr + 1.0f) * 2.0f;
            q = {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s};
        }
        else if (m00 > m11 && m00 > m22)
        {
            const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
            q = {0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
        }
        else if (m11 > m22)
        {
            const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
            q = {(m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s};
        }
        else
        {
            const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
            q = {(m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s};
        }
        return Normalize(q);
    }
}
