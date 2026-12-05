// SPDX-License-Identifier: GPL-3.0-or-later
// The model physics' bone spaces (M2PhysicsDetail.h), ported from wxl-modern-m2 physics/PhysicsSpace.cpp (dev
// d63e6d52): the client's bone matrices as row-vector affine transforms, composed and inverted, and a body's pose read
// from its bone's view-space matrix and written back to one.

#include "Engine/Source/Model2/M2PhysicsDetail.h"

#include "Engine/Source/Tempest/C44Matrix.h"

#include <cmath>
#include <cstring>

namespace M2Physics::Detail {

Affine FromMatrix(const C44Matrix& c)
{
    Affine a;
    const float m[9] = {c.a0, c.a1, c.a2, c.b0, c.b1, c.b2, c.c0, c.c1, c.c2};
    std::memcpy(a.m, m, sizeof m);
    a.t[0] = c.d0, a.t[1] = c.d1, a.t[2] = c.d2;
    return a;
}

void ToMatrix(const Affine& a, C44Matrix& c)
{
    c.a0 = a.m[0], c.a1 = a.m[1], c.a2 = a.m[2], c.a3 = 0.0f;
    c.b0 = a.m[3], c.b1 = a.m[4], c.b2 = a.m[5], c.b3 = 0.0f;
    c.c0 = a.m[6], c.c1 = a.m[7], c.c2 = a.m[8], c.c3 = 0.0f;
    c.d0 = a.t[0], c.d1 = a.t[1], c.d2 = a.t[2], c.d3 = 1.0f;
}

/// a then b.
Affine Then(const Affine& a, const Affine& b)
{
    Affine o;
    for (int r = 0; r < 3; ++r)
        for (int k = 0; k < 3; ++k)
            o.m[r * 3 + k] = a.m[r * 3 + 0] * b.m[0 * 3 + k] + a.m[r * 3 + 1] * b.m[1 * 3 + k] + a.m[r * 3 + 2] * b.m[2 * 3 + k];
    for (int k = 0; k < 3; ++k)
        o.t[k] = a.t[0] * b.m[0 * 3 + k] + a.t[1] * b.m[1 * 3 + k] + a.t[2] * b.m[2 * 3 + k] + b.t[k];
    return o;
}

bool Inverse(const Affine& a, Affine& o)
{
    const float* m = a.m;
    const float c0 = m[4] * m[8] - m[5] * m[7], c1 = m[5] * m[6] - m[3] * m[8], c2 = m[3] * m[7] - m[4] * m[6];
    const float det = m[0] * c0 + m[1] * c1 + m[2] * c2;
    if (!(std::fabs(det) > 1e-20f))
        return false;
    const float i = 1.0f / det;
    o.m[0] = c0 * i, o.m[1] = (m[2] * m[7] - m[1] * m[8]) * i, o.m[2] = (m[1] * m[5] - m[2] * m[4]) * i;
    o.m[3] = c1 * i, o.m[4] = (m[0] * m[8] - m[2] * m[6]) * i, o.m[5] = (m[2] * m[3] - m[0] * m[5]) * i;
    o.m[6] = c2 * i, o.m[7] = (m[1] * m[6] - m[0] * m[7]) * i, o.m[8] = (m[0] * m[4] - m[1] * m[3]) * i;
    for (int k = 0; k < 3; ++k)
        o.t[k] = -(a.t[0] * o.m[0 * 3 + k] + a.t[1] * o.m[1 * 3 + k] + a.t[2] * o.m[2 * 3 + k]);
    return true;
}

V3 Point(const float* p, const Affine& a)
{
    return {p[0] * a.m[0] + p[1] * a.m[3] + p[2] * a.m[6] + a.t[0], p[0] * a.m[1] + p[1] * a.m[4] + p[2] * a.m[7] + a.t[1],
            p[0] * a.m[2] + p[1] * a.m[5] + p[2] * a.m[8] + a.t[2]};
}

/// A body's pose from its bone's view-space matrix: the bone's world place relative to `origin`.
Pose PoseFromView(const C44Matrix& bone, const Affine& viewInv, const double* origin, const V3& rest)
{
    Affine w = Then(FromMatrix(bone), viewInv);
    w.t[0] = static_cast<float>(double(w.t[0]) - origin[0]);
    w.t[1] = static_cast<float>(double(w.t[1]) - origin[1]);
    w.t[2] = static_cast<float>(double(w.t[2]) - origin[2]);
    const V3 ra{w.m[0], w.m[1], w.m[2]}, rb{w.m[3], w.m[4], w.m[5]}, rc{w.m[6], w.m[7], w.m[8]};
    const float s = std::sqrt(ra.x * ra.x + ra.y * ra.y + ra.z * ra.z);
    Pose p;
    p.scale = s > 1e-6f ? s : 1.0f;
    // Row i of the row-vector matrix is the model's axis i in the world: the rotation's column i.
    p.rotation = FromAxes(ra, rb, rc);
    const float r[3] = {rest.x, rest.y, rest.z};
    p.origin = Point(r, w);
    return p;
}

/// The view-space matrix of a bone whose body is at `pose`: model point P to origin + s R (P - rest), then to view.
Affine ViewFromPose(const Pose& pose, const V3& rest, const double* origin, const Affine& view)
{
    Affine w;
    const V3 ax[3] = {Rotate(pose.rotation, {1, 0, 0}), Rotate(pose.rotation, {0, 1, 0}), Rotate(pose.rotation, {0, 0, 1})};
    for (int i = 0; i < 3; ++i)
        w.m[i * 3 + 0] = ax[i].x * pose.scale, w.m[i * 3 + 1] = ax[i].y * pose.scale, w.m[i * 3 + 2] = ax[i].z * pose.scale;
    const float r[3] = {rest.x, rest.y, rest.z};
    Affine linear = w;
    const V3 moved = Point(r, linear); // s R rest
    w.t[0] = pose.origin.x - moved.x;
    w.t[1] = pose.origin.y - moved.y;
    w.t[2] = pose.origin.z - moved.z;
    // To view: (w + origin) * V. origin * V + V.t in double (both large; their sum is the camera's distance).
    Affine out;
    for (int r2 = 0; r2 < 3; ++r2)
        for (int k = 0; k < 3; ++k)
            out.m[r2 * 3 + k] = w.m[r2 * 3 + 0] * view.m[0 * 3 + k] + w.m[r2 * 3 + 1] * view.m[1 * 3 + k] + w.m[r2 * 3 + 2] * view.m[2 * 3 + k];
    for (int k = 0; k < 3; ++k)
    {
        const double o = origin[0] * view.m[0 * 3 + k] + origin[1] * view.m[1 * 3 + k] + origin[2] * view.m[2 * 3 + k] + view.t[k];
        out.t[k] = static_cast<float>(double(w.t[0] * view.m[0 * 3 + k] + w.t[1] * view.m[1 * 3 + k] + w.t[2] * view.m[2 * 3 + k]) + o);
    }
    return out;
}

}
