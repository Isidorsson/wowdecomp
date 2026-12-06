#include <cmath>
#include "Engine/Source/Model2/M2GroundConformRule.h"
#include "Tools/Tests/Check.h"

// Tests for M2GroundConformRule: model and batch selection, setting clamps, and the pass matrices and volume.

using namespace M2GroundConformRule;

namespace {

bool Near(float value, float expected, float tolerance = 1e-3f) {
    return std::fabs(value - expected) <= tolerance * std::fmax(1.0f, std::fabs(expected));
}

// The world to the view as the client's camera has it: world x right, world y ahead (view z), world z up (view y),
// the eye @p height yards over the origin and @p back yards behind it.
C44Matrix View(float height, float back) {
    return C44Matrix(1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, -height, back, 1.0f);
}

// A model placed at (x, y, z) in the world, scaled, then seen through @p view.
C44Matrix Placed(const C44Matrix& view, float x, float y, float z, float scale = 1.0f) {
    C44Matrix world(scale);
    world.d0 = x;
    world.d1 = y;
    world.d2 = z;
    world.d3 = 1.0f;
    return world * view;
}

CAaBox Sheet(float half, float height) {
    CAaBox box;
    box.b = C3Vector(-half, -half, 0.0f);
    box.t = C3Vector(half, half, height);
    return box;
}

Model Ring() {
    const C44Matrix view = View(10.0f, 15.0f);
    return { "Spells\\Holy_Ring.m2", Sheet(2.0f, 0.05f), Placed(view, 0.0f, 0.0f, 0.0f), view, false, 0, 0.05f };
}

Batch Laid() {
    return { true, true, true, GxBlend_Add, false, false, false, Skip::NONE };
}

C3Vector Times(const C3Vector& p, const C44Matrix& rows) {
    // A point through rows uploaded as dot rows (a transposed matrix): x = dot(a, p), and so on.
    return C3Vector(rows.a0 * p.x + rows.a1 * p.y + rows.a2 * p.z + rows.a3,
        rows.b0 * p.x + rows.b1 * p.y + rows.b2 * p.z + rows.b3,
        rows.c0 * p.x + rows.c1 * p.y + rows.c2 * p.z + rows.c3);
}

}

TEST(ground_conform_lays_flat_free_spell_sheets) {
    CHECK(Verdict(Ring()) == Skip::NONE);
    Model base = Ring();
    base.attached = true;
    base.attachmentId = ATTACH_UNITEFFECT_BASE;
    CHECK(Verdict(base) == Skip::NONE);
}

TEST(ground_conform_leaves_other_folders) {
    Model m = Ring();
    m.path = "World\\Generic\\Rug.m2";
    CHECK(Verdict(m) == Skip::NOT_SPELL);
    m.path = "spellsword\\Ring.m2";
    CHECK(Verdict(m) == Skip::NOT_SPELL);
    m.path = nullptr;
    CHECK(Verdict(m) == Skip::NOT_SPELL);
    m.path = "SPELLS/Ring.m2";
    CHECK(Verdict(m) == Skip::NONE);
}

TEST(ground_conform_leaves_tall_and_empty_boxes) {
    Model m = Ring();
    m.box = Sheet(2.0f, 1.0f);
    CHECK(Verdict(m) == Skip::NOT_FLAT);
    m.box = Sheet(0.0f, 0.0f);
    CHECK(Verdict(m) == Skip::NOT_FLAT);
    m.box = Sheet(2.0f, 1.0f);
    m.flatness = 0.3f;
    CHECK(Verdict(m) == Skip::NONE);
}

TEST(ground_conform_measures_width_in_the_world) {
    Model m = Ring();
    m.box = Sheet(0.4f, 0.01f);
    CHECK(Verdict(m) == Skip::TOO_SMALL);
    m.toView = Placed(m.view, 0.0f, 0.0f, 0.0f, 3.0f);
    CHECK(Verdict(m) == Skip::NONE);
}

TEST(ground_conform_leaves_other_attachments) {
    Model m = Ring();
    m.attached = true;
    m.attachmentId = ATTACH_UNITEFFECT_HEAD;
    CHECK(Verdict(m) == Skip::NOT_AT_BASE);
}

TEST(ground_conform_leaves_tilted_sheets) {
    Model m = Ring();
    m.toView = C44Matrix::RotationAroundX(0.5f) * m.toView;
    CHECK(Verdict(m) == Skip::TILTED);
    m = Ring();
    m.toView = C44Matrix::RotationAroundX(0.1f) * m.toView;
    CHECK(Verdict(m) == Skip::NONE);
    m = Ring();
    m.toView = C44Matrix::RotationAroundZ(1.2f) * m.toView;
    CHECK(Verdict(m) == Skip::NONE);
}

TEST(ground_conform_lays_blends_it_can_carry) {
    CHECK(CompositeOf(GxBlend_Add) == Composite::ADD && CompositeOf(GxBlend_NoAlphaAdd) == Composite::ADD);
    CHECK(CompositeOf(GxBlend_Alpha) == Composite::OVER);
    CHECK(CompositeOf(GxBlend_BlendAdd) == Composite::OVER_PREMULTIPLIED);
    CHECK(CompositeOf(GxBlend_Opaque) == Composite::NONE && CompositeOf(GxBlend_AlphaKey) == Composite::NONE);
    CHECK(CompositeOf(GxBlend_Mod) == Composite::NONE && CompositeOf(GxBlend_Mod2x) == Composite::NONE);
    CHECK(CompositeBlend(Composite::ADD) == GxBlend_NoAlphaAdd);
    CHECK(CompositeBlend(Composite::OVER) == GxBlend_BlendAdd && CompositeBlend(Composite::OVER_PREMULTIPLIED) == GxBlend_BlendAdd);
}

TEST(ground_conform_batches_laid) {
    CHECK(Conforms(Laid()));
    Batch b = Laid();
    b.on = false;
    CHECK(!Conforms(b));
    b = Laid();
    b.vulkan = false;
    CHECK(!Conforms(b));
    b = Laid();
    b.worldScene = false;
    CHECK(!Conforms(b));
    b = Laid();
    b.writesDepth = true;
    CHECK(!Conforms(b));
    b = Laid();
    b.depthOnly = true;
    CHECK(!Conforms(b));
    b = Laid();
    b.liquidClip = true;
    CHECK(!Conforms(b));
    b = Laid();
    b.skip = Skip::TILTED;
    CHECK(!Conforms(b));
    b = Laid();
    b.gxBlend = GxBlend_Mod;
    CHECK(!Conforms(b));
}

TEST(ground_conform_settings_clamped) {
    CHECK(ClampedFlatness(0.0f) == FLATNESS_MIN && ClampedFlatness(9.0f) == FLATNESS_MAX && ClampedFlatness(0.05f) == 0.05f);
    CHECK(ClampedReach(-1.0f) == REACH_MIN && ClampedReach(100.0f) == REACH_MAX);
    CHECK(ClampedResolution(512) == 512 && ClampedResolution(700) == 512 && ClampedResolution(1024) == 1024);
    CHECK(ClampedResolution(0) == RESOLUTION_MIN && ClampedResolution(1 << 20) == RESOLUTION_MAX);
}

TEST(ground_conform_offscreen_rows_put_the_sheet_across_the_target) {
    const Model m = Ring();
    Passes p {};
    CHECK(Build(m.box, m.toView, 2.5f, p));
    // The sheet's middle to the target's middle, its box with the margin to the edges.
    const C3Vector middle = Times(C3Vector(0.0f, 0.0f, 0.0f) * m.toView, p.projection);
    CHECK(Near(middle.x + 1.0f, 1.0f) && Near(middle.y + 1.0f, 1.0f) && Near(middle.z, 0.5f));
    const float edge = 2.0f + PADDING * 4.0f;
    const C3Vector corner = Times(C3Vector(edge, -edge, 0.03f) * m.toView, p.projection);
    CHECK(Near(corner.x, 1.0f) && Near(corner.y, -1.0f) && Near(corner.z, 0.5f));
}

TEST(ground_conform_frame_reads_the_target_where_the_offscreen_pass_drew) {
    const Model m = Ring();
    Passes p {};
    CHECK(Build(m.box, m.toView, 2.5f, p));
    const C3Vector points[] = { C3Vector(0.7f, -1.3f, 0.0f), C3Vector(-2.1f, 1.9f, 0.02f), C3Vector(1.5f, 1.5f, -0.4f) };
    for (const C3Vector& model : points) {
        const C3Vector view = model * m.toView;
        const C3Vector clip = Times(view, p.projection);
        const C3Vector frame = Times(view, p.frame);
        CHECK(Near(frame.x, 0.5f * (clip.x + 1.0f)));
        CHECK(Near(frame.y, 0.5f * (1.0f - clip.y)));
    }
}

TEST(ground_conform_height_spans_the_reach) {
    const Model m = Ring();
    Passes p {};
    CHECK(Build(m.box, m.toView, 2.5f, p));
    CHECK(Near(p.below, 2.5f) && Near(p.above, 1.0f));
    const float sheet = 0.025f; // the box's middle
    CHECK(Near(Times(C3Vector(0.0f, 0.0f, sheet - p.below) * m.toView, p.frame).z, -1.0f));
    CHECK(Near(Times(C3Vector(0.0f, 0.0f, sheet + p.above) * m.toView, p.frame).z, 1.0f));
    // Camera space here has world up along +y, so the model's z axis maps there.
    CHECK(Near(p.up.x + 1.0f, 1.0f) && Near(p.up.y, 1.0f) && Near(p.up.z + 1.0f, 1.0f));
}

TEST(ground_conform_wide_sheets_reach_by_their_slope) {
    Model m = Ring();
    m.box = Sheet(10.0f, 0.1f);
    Passes p {};
    CHECK(Build(m.box, m.toView, 2.5f, p));
    const float half = 10.0f + PADDING * 20.0f;
    CHECK(Near(p.below, SLOPE_RATIO * half) && Near(p.above, SLOPE_RATIO * half));
}

TEST(ground_conform_box_drawn_from_outside_and_inside) {
    const Model m = Ring();
    Passes p {};
    CHECK(Build(m.box, m.toView, 2.5f, p));
    // The eye 10 yards up, 15 back: over the box and in front of it, so its top and front faces are left out.
    CHECK(p.vertexCount == 4 * 6);
    for (uint32_t i = 0; i < p.vertexCount; i++) {
        const C3Vector frame = Times(p.corners[i], p.frame);
        CHECK(frame.x > -1e-3f && frame.x < 1.001f && frame.y > -1e-3f && frame.y < 1.001f && std::fabs(frame.z) < 1.001f);
    }
    const C44Matrix inside = View(1.0f, 0.0f);
    CHECK(Build(m.box, Placed(inside, 0.0f, 0.0f, 0.0f), 2.5f, p));
    CHECK(p.vertexCount == 6 * 6);
}

TEST(ground_conform_singular_matrices_build_nothing) {
    Passes p {};
    CHECK(!Build(Ring().box, C44Matrix(0.0f), 2.5f, p));
}
