// SPDX-License-Identifier: GPL-3.0-or-later
// The solver's joint arithmetic (physics/SolverInternal.hpp): a body's inverse mass and inertia, the positional and angular
// corrections between two bodies, the springs' compliance, the angular damping.

#include "Engine/Source/Model2/ModernM2/physics/SolverInternal.hpp"

#include <algorithm>
#include <cmath>

namespace ModernM2::physics::detail
{
    Inverse InverseOf(const Body& b, const BodyState& s, float scale)
    {
        Inverse out;
        if (!b.dynamic)
            return out;
        out.m = b.invMass;
        // R I^-1 R^T, the inertia of a body `scale` times its size (its mass kept): over scale^2.
        const V3 c0 = Rotate(s.q, {1, 0, 0}), c1 = Rotate(s.q, {0, 1, 0}), c2 = Rotate(s.q, {0, 0, 1});
        const float r[9] = {c0.x, c1.x, c2.x, c0.y, c1.y, c2.y, c0.z, c1.z, c2.z};
        float t[9];
        for (int a = 0; a < 3; ++a)
            for (int k = 0; k < 3; ++k)
                t[a * 3 + k] = r[a * 3 + 0] * b.invInertia[0 * 3 + k] + r[a * 3 + 1] * b.invInertia[1 * 3 + k] + r[a * 3 + 2] * b.invInertia[2 * 3 + k];
        const float k2 = 1.0f / std::max(scale * scale, 1e-6f);
        for (int a = 0; a < 3; ++a)
            for (int k = 0; k < 3; ++k)
                out.i[a * 3 + k] = (t[a * 3 + 0] * r[k * 3 + 0] + t[a * 3 + 1] * r[k * 3 + 1] + t[a * 3 + 2] * r[k * 3 + 2]) * k2;
        return out;
    }

    /// Moves A's point at rA and B's at rB together by `d` (B's minus A's), weighted (XPBD positional correction),
    /// with `soft` (alpha tilde over the generalised inverse mass; 0: rigid).
    void Positional(BodyState& A, const Inverse& ia, BodyState& B, const Inverse& ib, V3 rA, V3 rB, V3 d, float soft)
    {
        const float c = Length(d);
        if (c < 1e-7f)
            return;
        const V3 n = d * (1.0f / c);
        const V3 ra = Cross(rA, n), rb = Cross(rB, n);
        const float wa = ia.m + Dot(ra, Apply(ia.i, ra)), wb = ib.m + Dot(rb, Apply(ib.i, rb)), w = wa + wb;
        if (w <= 0.0f)
            return;
        const V3 p = n * (c / (w * (1.0f + soft)));
        if (ia.m > 0.0f)
        {
            A.x = A.x + p * ia.m;
            A.q = Turn(A.q, Apply(ia.i, Cross(rA, p)));
        }
        if (ib.m > 0.0f)
        {
            B.x = B.x - p * ib.m;
            B.q = Turn(B.q, Apply(ib.i, Cross(rB, p)) * -1.0f);
        }
    }

    /// Turns B by `r` relative to A (axis times angle), shared by their inverse inertias, with `soft` as above.
    void Angular(BodyState& A, const Inverse& ia, BodyState& B, const Inverse& ib, V3 r, float soft)
    {
        const float th = Length(r);
        if (th < 1e-7f)
            return;
        const V3 n = r * (1.0f / th);
        const float wa = Dot(n, Apply(ia.i, n)), wb = Dot(n, Apply(ib.i, n)), w = wa + wb;
        if (w <= 0.0f)
            return;
        const V3 p = n * (th / (w * (1.0f + soft)));
        if (ia.m > 0.0f)
            A.q = Turn(A.q, Apply(ia.i, p) * -1.0f);
        if (ib.m > 0.0f)
            B.q = Turn(B.q, Apply(ib.i, p));
    }

    /// A spring of `hz` over a step of `h` as XPBD compliance over the generalised inverse mass: 1 / (omega h)^2.
    float Soft(float hz, float h)
    {
        const float o = 2.0f * kPi * hz * h;
        return 1.0f / std::max(o * o, 1e-12f);
    }

    /// Damps B's angular velocity relative to A's by `k` (0 to 1) of it, shared by their inverse inertias.
    void DampAngular(BodyState& A, const Inverse& ia, BodyState& B, const Inverse& ib, float k)
    {
        const V3 rel = B.w - A.w;
        const float l = Length(rel);
        if (l < 1e-7f || k <= 0.0f)
            return;
        const V3 n = rel * (1.0f / l);
        const float wa = Dot(n, Apply(ia.i, n)), wb = Dot(n, Apply(ib.i, n)), w = wa + wb;
        if (w <= 0.0f)
            return;
        const float dv = l * std::min(k, 1.0f);
        if (ia.m > 0.0f)
            A.w = A.w + n * (dv * wa / w);
        if (ib.m > 0.0f)
            B.w = B.w - n * (dv * wb / w);
    }
}
