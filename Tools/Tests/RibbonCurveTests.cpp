#include <cmath>
#include <vector>
#include "Engine/Source/Services/RibbonCurve.h"
#include "Tools/Tests/Check.h"

// A ribbon's curve (RibbonCurve.h): through every edge, straight and evenly spaced on a straight trail at an even rate,
// closer to a circle than the chords on a turning one, the colour and coordinates read linearly, the ring read across
// its end, edges of one time left uncut and never a number that is not one.

using namespace RibbonCurve;

namespace {

struct Side {
    float x, y, z;
};

// A ring of count edges whose live ones start at read: edge k (oldest first) below and above at at(k), aged age(k).
template <class At, class Age>
struct MadeRing {
    std::vector<CGxVertexPCT> vertices;
    std::vector<float> ages;
    Ring ring;

    MadeRing(uint32_t count, uint32_t read, uint32_t live, At at, Age age) : vertices(2 * count), ages(count, 99.0f) {
        for (uint32_t k = 0; k < live; k++) {
            uint32_t i = (read + k) % count;
            Side below, above;
            at(k, below, above);
            for (uint32_t side = 0; side < 2; side++) {
                CGxVertexPCT& v = vertices[2 * i + side];
                const Side& s = side ? above : below;
                v.p.x = s.x;
                v.p.y = s.y;
                v.p.z = s.z;
                v.c.b = static_cast<uint8_t>(10 * k);
                v.c.g = 200;
                v.c.r = static_cast<uint8_t>(255 - 10 * k);
                v.c.a = 128;
                v.tc.x = 0.1f * static_cast<float>(k);
                v.tc.y = static_cast<float>(side);
            }
            ages[i] = age(k);
        }
        ring = { vertices.data(), ages.data(), count, read, (read + live - 1) % count };
    }
};

template <class At, class Age>
MadeRing<At, Age> Make(uint32_t count, uint32_t read, uint32_t live, At at, Age age) {
    return MadeRing<At, Age>(count, read, live, at, age);
}

bool Finite(const CGxVertexPCT& v) {
    return std::isfinite(v.p.x) && std::isfinite(v.p.y) && std::isfinite(v.p.z) && std::isfinite(v.tc.x) && std::isfinite(v.tc.y);
}

// A turning trail's live edges.
constexpr uint32_t TURN_LIVE = 7;

// A straight trail at 20 yards a second, 12 edges a second, its head just emitted.
constexpr uint32_t STRAIGHT_LIVE = 9;

auto StraightAt = [](uint32_t k, Side& below, Side& above) {
    float x = 20.0f * static_cast<float>(k) / 12.0f;
    below = { x, 0.0f, -0.1f };
    above = { x, 0.0f, 0.1f };
};

auto StraightAge = [](uint32_t k) {
    return static_cast<float>(STRAIGHT_LIVE - 1 - k) / 12.0f;
};

}

TEST(ribbon_curves_cut_each_segment_into_steps_and_keep_the_head) {
    auto made = Make(12, 0, STRAIGHT_LIVE, StraightAt, StraightAge);
    CHECK(made.ring.Edges() == STRAIGHT_LIVE);
    std::vector<CGxVertexPCT> out(2 * MostPoints(STRAIGHT_LIVE, 4));

    CHECK(Subdivide(made.ring, 4, out.data()) == (STRAIGHT_LIVE - 1) * 4 + 1);
    CHECK(MostPoints(STRAIGHT_LIVE, 4) == (STRAIGHT_LIVE - 1) * 4 + 1);
    CHECK(MostPoints(0, 4) == 0);
}

TEST(ribbon_curves_of_a_straight_even_trail_are_straight_and_evenly_spaced) {
    auto made = Make(12, 0, STRAIGHT_LIVE, StraightAt, StraightAge);
    std::vector<CGxVertexPCT> out(2 * MostPoints(STRAIGHT_LIVE, 4));
    uint32_t points = Subdivide(made.ring, 4, out.data());

    for (uint32_t i = 0; i < points; i++) {
        CHECK(std::fabs(out[2 * i].p.x - 20.0f * static_cast<float>(i) / 48.0f) < 1e-4f);
        CHECK(std::fabs(out[2 * i].p.y) < 1e-6f && std::fabs(out[2 * i + 1].p.z - 0.1f) < 1e-6f);
    }
}

TEST(ribbon_curves_pass_through_every_edge_with_its_colour_and_coordinates) {
    auto made = Make(12, 0, STRAIGHT_LIVE, StraightAt, StraightAge);
    std::vector<CGxVertexPCT> out(2 * MostPoints(STRAIGHT_LIVE, 4));
    Subdivide(made.ring, 4, out.data());

    for (uint32_t k = 0; k < STRAIGHT_LIVE; k++) {
        for (uint32_t side = 0; side < 2; side++) {
            const CGxVertexPCT& point = out[2 * (4 * k) + side];
            const CGxVertexPCT& edge = made.vertices[2 * k + side];
            CHECK(point.p.x == edge.p.x && point.p.z == edge.p.z && point.c.b == edge.c.b && point.c.r == edge.c.r && point.tc.x == edge.tc.x);
        }
    }
}

TEST(ribbon_curves_read_colour_and_coordinates_linearly_between_edges) {
    auto made = Make(12, 0, STRAIGHT_LIVE, StraightAt, StraightAge);
    std::vector<CGxVertexPCT> out(2 * MostPoints(STRAIGHT_LIVE, 4));
    Subdivide(made.ring, 4, out.data());

    // Half way between edges 0 and 1.
    CHECK(out[2 * 2].c.b == 5 && out[2 * 2].c.r == 250 && out[2 * 2].c.g == 200 && out[2 * 2].c.a == 128);
    CHECK(std::fabs(out[2 * 2].tc.x - 0.05f) < 1e-6f && out[2 * 2 + 1].tc.y == 1.0f);
}

TEST(ribbon_curves_follow_a_turn_closer_than_the_chords_across_the_rings_end) {
    // An edge every 30 degrees of a circle of radius 1.6, the live edges wrapping past the ring's end.
    auto at = [](uint32_t k, Side& below, Side& above) {
        float t = 0.5235988f * static_cast<float>(k);
        below = { 1.6f * std::cos(t), 1.6f * std::sin(t), 0.0f };
        above = { below.x, below.y, 0.3f };
    };
    auto age = [](uint32_t k) { return 0.01f * static_cast<float>(TURN_LIVE - 1 - k); };
    uint32_t live = TURN_LIVE;
    auto made = Make(10, 6, live, at, age);
    CHECK(made.ring.Edges() == live && made.ring.write == 2);
    std::vector<CGxVertexPCT> out(2 * MostPoints(live, 8));
    uint32_t points = Subdivide(made.ring, 8, out.data());
    CHECK(points == 6 * 8 + 1);

    // The inner segments (the ends' tangents are one-sided).
    float worst = 0.0f;
    for (uint32_t i = 8; i < points - 8; i++) {
        worst = std::fmax(worst, std::fabs(std::hypot(out[2 * i].p.x, out[2 * i].p.y) - 1.6f));
    }
    float chordGap = 1.6f * (1.0f - std::cos(0.2617994f));
    CHECK(worst < 0.2f * chordGap);
    for (uint32_t i = 0; i < 2 * points; i++) {
        CHECK(Finite(out[i]));
    }
}

TEST(ribbon_curves_leave_edges_of_one_time_uncut) {
    auto at = [](uint32_t k, Side& below, Side& above) {
        below = { static_cast<float>(k), 0.0f, 0.0f };
        above = { static_cast<float>(k), 0.0f, 1.0f };
    };
    auto age = [](uint32_t k) { return k < 2 ? 0.5f : 0.0f; };
    auto made = Make(8, 0, 4, at, age);
    std::vector<CGxVertexPCT> out(2 * MostPoints(4, 4));

    // Edges 0 and 1 share a time, as do 2 and 3: one point each, four steps between 1 and 2, then the head.
    uint32_t points = Subdivide(made.ring, 4, out.data());
    CHECK(points == 1 + 4 + 1 + 1);
    for (uint32_t i = 0; i < 2 * points; i++) {
        CHECK(Finite(out[i]));
    }
}

TEST(ribbon_curves_of_one_or_two_edges_of_one_time_are_their_edges) {
    auto at = [](uint32_t k, Side& below, Side& above) {
        below = { static_cast<float>(k), 0.0f, 0.0f };
        above = { static_cast<float>(k), 0.0f, 1.0f };
    };
    auto flat = [](uint32_t) { return 0.0f; };
    auto two = Make(4, 3, 2, at, flat);
    auto one = Make(4, 1, 1, at, flat);
    std::vector<CGxVertexPCT> out(2 * MostPoints(2, 4));

    CHECK(Subdivide(two.ring, 4, out.data()) == 2);
    CHECK(Subdivide(one.ring, 4, out.data()) == 1);
    CHECK(Subdivide(one.ring, 0, out.data()) == 1);
    CHECK(out[0].p.x == 0.0f && out[1].p.z == 1.0f);
}

TEST(ribbon_curves_fit_sixteen_bit_indices_or_are_not_drawn) {
    CHECK(Fits(2, STEPS));
    CHECK(!Fits(1, STEPS));
    CHECK(Fits((MOST_POINTS - 1) / STEPS + 1, STEPS));
    CHECK(!Fits((MOST_POINTS - 1) / STEPS + 2, STEPS));
    CHECK(2 * MOST_POINTS - 1 <= 0xFFFF);
}
