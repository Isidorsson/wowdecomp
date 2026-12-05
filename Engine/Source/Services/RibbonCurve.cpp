// SPDX-License-Identifier: GPL-3.0-or-later
// A ribbon's edges joined by a cubic between each two (RibbonCurve.h).

#include "Engine/Source/Services/RibbonCurve.h"

namespace RibbonCurve {

namespace {

constexpr uint32_t SIDES = 2;  // below, above

// An edge's time: minus its age (the newest is the latest).
float Time(const Ring& ring, uint32_t k) {
    return -ring.ages[ring.At(k)];
}

const C3Vector& Position(const Ring& ring, uint32_t k, uint32_t side) {
    return ring.vertices[SIDES * ring.At(k) + side].p;
}

// A side's tangent (per second) at edge k of n: over its two neighbours, one-sided at the ends; none when they share a
// time.
C3Vector Tangent(const Ring& ring, uint32_t n, uint32_t k, uint32_t side) {
    uint32_t before = k ? k - 1 : 0;
    uint32_t after = k + 1 < n ? k + 1 : n - 1;
    float span = Time(ring, after) - Time(ring, before);
    if (span <= SAME_TIME) {
        return C3Vector(0.0f, 0.0f, 0.0f);
    }
    const C3Vector& a = Position(ring, before, side);
    const C3Vector& b = Position(ring, after, side);
    return C3Vector((b.x - a.x) / span, (b.y - a.y) / span, (b.z - a.z) / span);
}

uint8_t Mix(uint8_t a, uint8_t b, float t) {
    float v = static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * t + 0.5f;
    return static_cast<uint8_t>(v < 0.0f ? 0.0f : v > 255.0f ? 255.0f : v);
}

// The Hermite weights at t of a segment h seconds long: P0, h M0, P1, h M1.
struct Weights {
    float p0, m0, p1, m1;
};

Weights HermiteAt(float t, float h) {
    float t2 = t * t;
    float t3 = t2 * t;
    return { 2.0f * t3 - 3.0f * t2 + 1.0f, (t3 - 2.0f * t2 + t) * h, -2.0f * t3 + 3.0f * t2, (t3 - t2) * h };
}

float Along(float a, float m0, float b, float m1, const Weights& w) {
    return w.p0 * a + w.m0 * m0 + w.p1 * b + w.m1 * m1;
}

// One side of a point at t inside the segment from a to b (step 0 is a itself).
void WritePoint(const CGxVertexPCT& a, const CGxVertexPCT& b, const C3Vector& m0, const C3Vector& m1, float t, float h,
    CGxVertexPCT& out) {
    if (t == 0.0f) {
        out = a;
        return;
    }
    Weights w = HermiteAt(t, h);
    out.p = C3Vector(Along(a.p.x, m0.x, b.p.x, m1.x, w), Along(a.p.y, m0.y, b.p.y, m1.y, w), Along(a.p.z, m0.z, b.p.z, m1.z, w));
    out.c.b = Mix(a.c.b, b.c.b, t);
    out.c.g = Mix(a.c.g, b.c.g, t);
    out.c.r = Mix(a.c.r, b.c.r, t);
    out.c.a = Mix(a.c.a, b.c.a, t);
    out.tc.x = a.tc.x + (b.tc.x - a.tc.x) * t;
    out.tc.y = a.tc.y + (b.tc.y - a.tc.y) * t;
}

// The segment from edge k to k + 1 of n, cut into steps (one when the two share a time); returns the points written.
uint32_t WriteSegment(const Ring& ring, uint32_t n, uint32_t k, uint32_t steps, CGxVertexPCT* out) {
    float h = Time(ring, k + 1) - Time(ring, k);
    uint32_t cut = h > SAME_TIME ? steps : 1;
    const CGxVertexPCT* from = &ring.vertices[SIDES * ring.At(k)];
    const CGxVertexPCT* to = &ring.vertices[SIDES * ring.At(k + 1)];
    for (uint32_t side = 0; side < SIDES; side++) {
        C3Vector m0 = cut > 1 ? Tangent(ring, n, k, side) : C3Vector(0.0f, 0.0f, 0.0f);
        C3Vector m1 = cut > 1 ? Tangent(ring, n, k + 1, side) : C3Vector(0.0f, 0.0f, 0.0f);
        for (uint32_t s = 0; s < cut; s++) {
            float t = static_cast<float>(s) / static_cast<float>(cut);
            WritePoint(from[side], to[side], m0, m1, t, h, out[SIDES * s + side]);
        }
    }
    return cut;
}

}

bool Fits(uint32_t edges, uint32_t steps) {
    return edges >= 2 && MostPoints(edges, steps) <= MOST_POINTS;
}

uint32_t Subdivide(const Ring& ring, uint32_t steps, CGxVertexPCT* out) {
    uint32_t n = ring.Edges();
    if (!n || !out || !ring.vertices || !ring.ages) {
        return 0;
    }
    if (steps < 1) {
        steps = 1;
    }

    uint32_t points = 0;
    for (uint32_t k = 0; k + 1 < n; k++) {
        points += WriteSegment(ring, n, k, steps, out + SIDES * points);
    }
    out[SIDES * points] = ring.vertices[SIDES * ring.At(n - 1)];
    out[SIDES * points + 1] = ring.vertices[SIDES * ring.At(n - 1) + 1];
    return points + 1;
}

}
