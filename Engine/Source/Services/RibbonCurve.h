// SPDX-License-Identifier: GPL-3.0-or-later
// A ribbon's edges joined by a cubic between each two, cut into steps, as retail draws its ribbons, instead of the
// client's straight chords. Ported from wxl-modern-m2 render/RibbonSpline.hpp (dev d63e6d52); no client state, so the
// tests build it alone. CRibbonEmitter::Render draws the curve when CM2SceneRender::DrawRibbon asks for it (the CVar
// modelRibbonCurve).
//
// Retail (vertex\gpuribbon.bls) draws each segment between two edges as a cubic of each side, sampled at
// t = step / steps, and reads the coordinates, age and colour linearly in t. The cubics are made on retail's CPU, so
// which cubic is not confirmed. Here, as upstream: a Hermite cubic of each side through the two edges, its tangents
// taken from the neighbouring edges over their ages (Catmull-Rom on the edges' times, one-sided at the two ends), so the
// curve passes through every edge the client draws and a ribbon emitted at an even rate keeps its spacing.

#ifndef ENGINE_SOURCE_SERVICES_RIBBONCURVE_H
#define ENGINE_SOURCE_SERVICES_RIBBONCURVE_H

#include <cstdint>
#include "Engine/Source/Gx/CGxVertexPCT.h"

namespace RibbonCurve {

// The steps a segment is cut into (retail's count is set on its CPU; not confirmed).
constexpr uint32_t STEPS = 4;
// The points a curve takes at most: the client's indices are 16 bits, two vertices a point.
constexpr uint32_t MOST_POINTS = 0x7FFF;
// Two edges closer in time than this are one point: no tangent is taken over them, no step is cut between them.
constexpr float SAME_TIME = 1.0e-5f;

// The ring the emitter keeps its edges in (CRibbonEmitter): two vertices an edge (below, above), each edge's age, read
// the oldest and write the newest, drawn too.
struct Ring {
    const CGxVertexPCT* vertices = nullptr;
    const float* ages = nullptr;
    uint32_t count = 0;
    uint32_t read = 0;
    uint32_t write = 0;

    uint32_t Edges() const {
        return count ? (write + count - read) % count + 1 : 0;
    }

    uint32_t At(uint32_t k) const {
        return (read + k) % count;
    }
};

// The points a curve of edges takes: steps a segment and the newest edge.
constexpr uint32_t MostPoints(uint32_t edges, uint32_t steps) {
    return edges ? (edges - 1) * steps + 1 : 0;
}

// Whether a ring of edges is drawn as a curve: two edges at least, and no more points than 16-bit indices reach.
bool Fits(uint32_t edges, uint32_t steps);

// Writes the ring's curve into out (room for 2 * MostPoints vertices), oldest first, two vertices a point; returns the
// points written. A segment between two edges of one time is not cut (its first edge alone).
uint32_t Subdivide(const Ring& ring, uint32_t steps, CGxVertexPCT* out);

}

#endif
