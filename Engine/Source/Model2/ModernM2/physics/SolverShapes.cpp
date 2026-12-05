// SPDX-License-Identifier: GPL-3.0-or-later
// The rig's shapes measured for the solver's preparation (physics/Solver.cpp): a shape's mass, centre and inertia, and a
// rounded box fitted to points along their principal axes.

#include "Engine/Source/Model2/ModernM2/physics/SolverInternal.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ModernM2::physics::detail
{
    /// One shape's mass, centre (from the body's origin) and inertia about that centre. Sizes and the mass of a
    /// convex hull or box are approximations: a capsule as a cylinder its length plus a radius, a hull as half
    /// of its bounding box.
    bool ShapeMass(const format::phys::Rig& rig, const format::phys::Shape& s, float& mass, V3& centre, M3& inertia)
    {
        using format::phys::ShapeType;
        const float density = s.density > 0.0f ? s.density : 1000.0f;
        switch (static_cast<ShapeType>(s.type))
        {
            case ShapeType::Capsule:
            {
                const auto& c = rig.capsules[s.index];
                const V3 a = Of(c.a), b = Of(c.b);
                const float r = std::max(c.radius, 0.005f), len = Length(b - a);
                mass = density * (kPi * r * r * len + 4.0f / 3.0f * kPi * r * r * r);
                centre = (a + b) * 0.5f;
                const float l = len + r, along = mass * r * r * 0.5f, across = mass * (3.0f * r * r + l * l) / 12.0f;
                inertia = AxisTensor(across, along - across, len > 1e-6f ? (b - a) * (1.0f / len) : V3{0, 0, 1});
                return true;
            }
            case ShapeType::Sphere:
            {
                const auto& c = rig.spheres[s.index];
                const float r = std::max(c.radius, 0.005f);
                mass = density * 4.0f / 3.0f * kPi * r * r * r;
                centre = Of(c.centre);
                inertia = AxisTensor(0.4f * mass * r * r, 0.0f, {});
                return true;
            }
            case ShapeType::Box:
            {
                const auto& c = rig.boxes[s.index];
                const V3 e{std::fabs(c.c.x), std::fabs(c.c.y), std::fabs(c.c.z)};
                mass = density * 8.0f * e.x * e.y * e.z;
                centre = Of(c.frame.origin);
                const V3 axes[3] = {Unit(Of(c.frame.x)), Unit(Of(c.frame.y)), Unit(Of(c.frame.z))};
                const float d[3] = {mass * (e.y * e.y + e.z * e.z) / 3.0f, mass * (e.x * e.x + e.z * e.z) / 3.0f,
                                    mass * (e.x * e.x + e.y * e.y) / 3.0f};
                inertia = {};
                for (int k = 0; k < 3; ++k)
                    inertia = Add(inertia, AxisTensor(0.0f, d[k], axes[k]));
                return mass > 0.0f;
            }
            case ShapeType::Polytope:
            {
                const auto& p = rig.polytopes[s.index];
                if (!p.count || p.first + p.count > rig.hullVertices.size())
                    return false;
                V3 lo = Of(rig.hullVertices[p.first]), hi = lo, sum{};
                for (uint32_t v = 0; v < p.count; ++v)
                {
                    const V3 q = Of(rig.hullVertices[p.first + v]);
                    lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)};
                    hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)};
                    sum = sum + q;
                }
                const V3 e = (hi - lo) * 0.5f;
                mass = density * 0.5f * 8.0f * std::max(e.x, 0.005f) * std::max(e.y, 0.005f) * std::max(e.z, 0.005f);
                centre = sum * (1.0f / float(p.count));
                inertia = {};
                inertia.m[0] = mass * (e.y * e.y + e.z * e.z) / 3.0f;
                inertia.m[4] = mass * (e.x * e.x + e.z * e.z) / 3.0f;
                inertia.m[8] = mass * (e.x * e.x + e.y * e.y) / 3.0f;
                return true;
            }
        }
        return false;
    }

    namespace
    {
        /// The principal axes of points (Jacobi on their covariance): the columns of `axes`.
        void Principal(const std::vector<V3>& points, V3 axes[3])
        {
            double mean[3] = {};
            for (const V3& p : points)
                mean[0] += p.x, mean[1] += p.y, mean[2] += p.z;
            for (double& m : mean)
                m /= double(points.size());
            double a[3][3] = {}, v[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            for (const V3& p : points)
            {
                const double d[3] = {p.x - mean[0], p.y - mean[1], p.z - mean[2]};
                for (int r = 0; r < 3; ++r)
                    for (int c = 0; c < 3; ++c)
                        a[r][c] += d[r] * d[c];
            }
            for (int sweep = 0; sweep < 12; ++sweep)
                for (int p = 0; p < 2; ++p)
                    for (int q = p + 1; q < 3; ++q)
                    {
                        if (std::fabs(a[p][q]) < 1e-15)
                            continue;
                        const double theta = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
                        const double t = (theta >= 0 ? 1.0 : -1.0) / (std::fabs(theta) + std::sqrt(theta * theta + 1.0));
                        const double c = 1.0 / std::sqrt(t * t + 1.0), s = t * c;
                        for (int k = 0; k < 3; ++k)
                        {
                            const double akp = a[k][p], akq = a[k][q];
                            a[k][p] = c * akp - s * akq;
                            a[k][q] = s * akp + c * akq;
                        }
                        for (int k = 0; k < 3; ++k)
                        {
                            const double apk = a[p][k], aqk = a[q][k];
                            a[p][k] = c * apk - s * aqk;
                            a[q][k] = s * apk + c * aqk;
                        }
                        for (int k = 0; k < 3; ++k)
                        {
                            const double vkp = v[k][p], vkq = v[k][q];
                            v[k][p] = c * vkp - s * vkq;
                            v[k][q] = s * vkp + c * vkq;
                        }
                    }
            for (int k = 0; k < 3; ++k)
                axes[k] = Unit({float(v[0][k]), float(v[1][k]), float(v[2][k])});
        }

    }

    /// A box core of points along their principal axes, rounded by its smallest half extent.
    void BoxOf(const std::vector<V3>& points, CollisionShape& out)
    {
        V3 axes[3];
        Principal(points, axes);
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        for (const V3& p : points)
            for (int k = 0; k < 3; ++k)
            {
                const float d = Dot(p, axes[k]);
                lo[k] = std::min(lo[k], d);
                hi[k] = std::max(hi[k], d);
            }
        float half[3];
        out.a = {};
        for (int k = 0; k < 3; ++k)
        {
            half[k] = std::max(0.0f, (hi[k] - lo[k]) * 0.5f);
            out.a = out.a + axes[k] * ((hi[k] + lo[k]) * 0.5f);
            out.axis[k] = axes[k];
        }
        out.box = true;
        out.radius = std::min({half[0], half[1], half[2]});
        out.half = {half[0] - out.radius, half[1] - out.radius, half[2] - out.radius};
    }
}
