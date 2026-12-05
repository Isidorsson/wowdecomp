#include <cmath>
#include "Engine/Source/Model2/M2DepthFadeRule.h"
#include "Tools/Tests/Check.h"

// The depth fade spike's rules: which model batches read the scene's depth, and the row that makes a depth-buffer
// value a distance again.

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
