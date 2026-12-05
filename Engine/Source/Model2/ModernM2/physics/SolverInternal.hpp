// SPDX-License-Identifier: GPL-3.0-or-later
// The solver's internal pieces (physics/Solver*.cpp): vector, quaternion and tensor arithmetic, the bodies' inverse
// masses and constraint corrections, shape placement and crossing, a shape's mass and a box fitted to points. Not the
// solver's interface (physics/Solver.hpp).

#pragma once

#include "Engine/Source/Model2/ModernM2/physics/Solver.hpp"

#include <cmath>
#include <vector>

namespace ModernM2::physics::detail
{
    inline constexpr float kPi = 3.14159265358979f;
    inline constexpr float kDegrees = kPi / 180.0f;

    inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
    inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    inline float Length(V3 a) { return std::sqrt(Dot(a, a)); }
    inline V3 Unit(V3 a)
    {
        const float l = Length(a);
        return l > 1e-12f ? a * (1.0f / l) : V3{};
    }

    inline V3 Of(const format::phys::Vec3& v) { return {v.x, v.y, v.z}; }

    struct M3
    {
        float m[9] = {};
    };

    /// A body's inverse mass and world inverse inertia at a step (zero for a kinematic body).
    struct Inverse
    {
        float m = 0.0f;
        float i[9] = {};
    };

    /// A shape's core in the simulation's space.
    struct Placed
    {
        bool box = false;
        V3 a, b, mid;
        V3 axis[3];
        float half[3] = {};
        float radius = 0.0f, bound = 0.0f;
    };

    // SolverMath.cpp
    Q Mul(Q a, Q b);
    Q Conj(Q q);
    Q Turn(Q q, V3 r);
    V3 RotationVector(Q q);
    V3 SmallRotation(Q q);
    M3 Add(M3 a, const M3& b);
    V3 Apply(const float* m, V3 v);
    M3 AxisTensor(float a, float b, V3 u);
    M3 Shift(float mass, V3 d);
    bool Invert(const M3& a, float* out);
    void Interpolate(const Pose& a, const Pose& b, float t, Pose& out);
    void Place(const Body& b, const Pose& pose, BodyState& s);

    // SolverJoints.cpp
    Inverse InverseOf(const Body& b, const BodyState& s, float scale);
    void Positional(BodyState& A, const Inverse& ia, BodyState& B, const Inverse& ib, V3 rA, V3 rB, V3 d, float soft);
    void Angular(BodyState& A, const Inverse& ia, BodyState& B, const Inverse& ib, V3 r, float soft);
    float Soft(float hz, float h);
    void DampAngular(BodyState& A, const Inverse& ia, BodyState& B, const Inverse& ib, float k);

    // SolverContacts.cpp
    Placed PlaceShape(const CollisionShape& c, const Body& body, const BodyState& st, float scale);
    Placed PlaceObstacle(const Obstacle& c);
    float Depth(const Placed& A, const Placed& B, V3& ca, V3& n);
    bool Separate(BodyState& A, const Inverse& ia, const Placed& sa, BodyState& B, const Inverse& ib, const Placed& sb);

    // SolverShapes.cpp
    bool ShapeMass(const format::phys::Rig& rig, const format::phys::Shape& s, float& mass, V3& centre, M3& inertia);
    void BoxOf(const std::vector<V3>& points, CollisionShape& out);
}
