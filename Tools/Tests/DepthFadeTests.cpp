#include <cmath>
#include "Engine/Source/Model2/M2DepthFadeRule.h"
#include "Tools/Tests/Check.h"

// The depth fade's rules: which model batches fade, how their blend takes it, and the rows the device reads (the
// depth row makes a depth-buffer value a distance again).

using namespace M2DepthFadeRule;

namespace {

constexpr float NEAR_PLANE = 0.2f;
constexpr float FAR_PLANE = 500.0f;

// D3D9's perspective z row (row vectors): z' = z f / (f - n) - n f / (f - n), divided by w = z.
constexpr float C2 = FAR_PLANE / (FAR_PLANE - NEAR_PLANE);
constexpr float D2 = -NEAR_PLANE * FAR_PLANE / (FAR_PLANE - NEAR_PLANE);

float Raw(float distance) {
    return (distance * C2 + D2) / distance;
}

float Distance(const Row& row, float raw) {
    return row.x / (raw - row.y);
}

bool Near(float value, float expected) {
    return std::fabs(value - expected) <= 1e-3f * std::fmax(1.0f, std::fabs(expected));
}

}

TEST(depth_fade_blended_batches_only) {
    CHECK(!Blended(M2BLEND_OPAQUE));
    CHECK(!Blended(M2BLEND_ALPHA_KEY));
    CHECK(Blended(M2BLEND_ALPHA));
    CHECK(Blended(M2BLEND_NO_ALPHA_ADD));
    CHECK(Blended(M2BLEND_ADD));
    CHECK(Blended(M2BLEND_MOD));
    CHECK(Blended(M2BLEND_MOD2X));
    CHECK(Blended(M2BLEND_BLEND_ADD));
    CHECK(!Blended(static_cast<M2BLEND>(M2BLEND_COUNT)));
}

TEST(depth_fade_debug_only_on_vulkan) {
    CHECK(Debugs(MODE_DEBUG, true, M2BLEND_ADD));
    CHECK(!Debugs(MODE_DEBUG, false, M2BLEND_ADD));
    CHECK(!Debugs(MODE_OFF, true, M2BLEND_ADD));
    CHECK(!Debugs(MODE_DEBUG, true, M2BLEND_OPAQUE));
}

TEST(depth_fade_modes_clamped) {
    CHECK(Clamped(-3) == MODE_OFF);
    CHECK(Clamped(2) == MODE_DEBUG);
    CHECK(Clamped(9) == MODE_DEBUG);
}

TEST(depth_fade_row_gives_the_distance_back) {
    Row row = DepthRow(C2, D2, 1920.0f, 1080.0f);
    CHECK(Near(Distance(row, 0.0f), NEAR_PLANE));
    CHECK(Near(Distance(row, 1.0f), FAR_PLANE));
    CHECK(Near(Distance(row, Raw(10.0f)), 10.0f));
    CHECK(Near(Distance(row, Raw(123.0f)), 123.0f));
    CHECK(Near(row.z, 1.0f / 1920.0f));
    CHECK(Near(row.w, 1.0f / 1080.0f));
}

TEST(depth_fade_row_of_an_empty_scene_reads_nothing) {
    Row row = DepthRow(C2, D2, 0.0f, 0.0f);
    CHECK(row.z == 0.0f && row.w == 0.0f);
}

TEST(depth_fade_row_takes_the_viewport_depth_range) {
    // A viewport drawing into [0.25, 0.75] of the depth buffer: its values are the projection's squeezed there.
    Row row = DepthRow(C2, D2, 1920.0f, 1080.0f, 0.25f, 0.75f);
    CHECK(Near(Distance(row, 0.25f + 0.5f * Raw(10.0f)), 10.0f));
    CHECK(Near(Distance(row, 0.25f + 0.5f * Raw(123.0f)), 123.0f));
}

namespace {

Batch Fading() {
    return { MODE_FADE, true, M2PASS_1, GxBlend_Add, false, false, true, true };
}

}

TEST(depth_fade_fades_blended_batches_of_the_world) {
    CHECK(Fades(Fading()));
    Batch b = Fading();
    b.pass = M2PASS_2;
    CHECK(Fades(b));
}

TEST(depth_fade_leaves_the_rest) {
    Batch b = Fading();
    b.mode = MODE_OFF;
    CHECK(!Fades(b));
    b = Fading();
    b.mode = MODE_DEBUG;
    CHECK(!Fades(b));
    b = Fading();
    b.vulkan = false;
    CHECK(!Fades(b));
    b = Fading();
    b.pass = M2PASS_0;
    CHECK(!Fades(b));
    b = Fading();
    b.depthOnly = true;
    CHECK(!Fades(b));
    b = Fading();
    b.writesDepth = true;
    CHECK(!Fades(b));
    b = Fading();
    b.worldScene = false;
    CHECK(!Fades(b));
    b = Fading();
    b.modelFades = false;
    CHECK(!Fades(b));
    b = Fading();
    b.conformed = true;
    CHECK(!Fades(b));
    b = Fading();
    b.gxBlend = GxBlend_Opaque;
    CHECK(!Fades(b));
    b.gxBlend = GxBlend_AlphaKey;
    CHECK(!Fades(b));
}

TEST(depth_fade_shares_by_blend) {
    Share s {};
    CHECK(ShareOf(GxBlend_Alpha, s) && s.alpha == 1.0f && s.colour == 0.0f);
    CHECK(ShareOf(GxBlend_Add, s) && s.alpha == 1.0f && s.colour == 0.0f);
    CHECK(ShareOf(GxBlend_Mod, s) && s.colour == 1.0f && s.neutral == 1.0f);
    CHECK(ShareOf(GxBlend_Mod2x, s) && s.colour == 1.0f && s.neutral == 0.5f);
    CHECK(ShareOf(GxBlend_NoAlphaAdd, s) && s.colour == 1.0f && s.neutral == 0.0f);
    CHECK(ShareOf(GxBlend_BlendAdd, s) && s.colour == 1.0f && s.neutral == 0.0f);
    CHECK(!ShareOf(GxBlend_Opaque, s));
    CHECK(!ShareOf(GxBlend_AlphaKey, s));
    CHECK(!ShareOf(GxBlend_ConstantAlpha, s));
}

TEST(depth_fade_models_by_folder) {
    CHECK(ModelFades("Spells\\Fire_Blast.m2", MODELS_EFFECTS));
    CHECK(ModelFades("PARTICLES/Smoke.m2", MODELS_EFFECTS));
    CHECK(!ModelFades("World\\Generic\\Torch.m2", MODELS_EFFECTS));
    CHECK(ModelFades("World\\Generic\\Torch.m2", MODELS_WORLD));
    CHECK(!ModelFades("Creature\\Wolf\\Wolf.m2", MODELS_WORLD));
    CHECK(!ModelFades("Item\\ObjectComponents\\Head\\Helm.m2", MODELS_WORLD));
    CHECK(!ModelFades("Spellsword\\A.m2", MODELS_WORLD));
    CHECK(!ModelFades("Spells", MODELS_WORLD));
    CHECK(!ModelFades(nullptr, MODELS_WORLD));
    CHECK(ModelFades("Creature\\Wolf\\Wolf.m2", MODELS_ALL));
    CHECK(ClampedModels(-1) == MODELS_ALL && ClampedModels(1) == MODELS_WORLD && ClampedModels(7) == MODELS_EFFECTS);
}

TEST(depth_fade_rows_carry_the_settings_clamped) {
    Share s { 1.0f, 1.0f, 0.5f };
    Rows rows = FadeRows(DepthRow(C2, D2, 100.0f, 50.0f), 2.0f, 1.5f, s);
    CHECK(rows.fade.x == 2.0f && rows.fade.y == 1.5f && rows.fade.z == 1.0f && rows.fade.w == 1.0f);
    CHECK(rows.neutral.x == 0.5f && rows.neutral.y == 0.5f && rows.neutral.z == 0.5f);
    CHECK(Near(rows.depth.z, 0.01f) && Near(rows.depth.w, 0.02f));
    rows = FadeRows(DepthRow(C2, D2, 100.0f, 50.0f), 0.0f, 100.0f, s);
    CHECK(rows.fade.x == SCALE_MIN && rows.fade.y == EXPONENT_MAX);
    CHECK(sizeof(Rows) == 3 * 4 * sizeof(float));
}
