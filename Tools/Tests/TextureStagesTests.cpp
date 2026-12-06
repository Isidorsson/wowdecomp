#include "Engine/Source/Model2/M2TextureStages.h"
#include "Tools/Tests/Check.h"

// The texture stages a model batch sets: two at most with the programs on, every texture on the fixed-function path.

using namespace M2TextureStages;

TEST(texture_stages_keep_a_batch_of_two_or_fewer_whole) {
    CHECK(Bound(0, true) == 0);
    CHECK(Bound(1, true) == 1);
    CHECK(Bound(2, true) == 2);
}

TEST(texture_stages_give_a_batch_of_three_or_more_two_with_the_programs) {
    CHECK(Bound(3, true) == PROGRAM_STAGES);
    CHECK(Bound(4, true) == PROGRAM_STAGES);
    CHECK(Bound(0xFFFF, true) == PROGRAM_STAGES);
}

TEST(texture_stages_keep_every_texture_on_the_fixed_function_path) {
    CHECK(Bound(1, false) == 1);
    CHECK(Bound(3, false) == 3);
    CHECK(Bound(4, false) == 4);
}

TEST(texture_stages_stop_before_the_suns_constants) {
    // Stage k's matrix takes vertex constants c(6 + 2k) and c(7 + 2k) (CShaderEffect::SetTexMtx); c10 is the sun's.
    constexpr uint32_t SUN_COLOUR = 10;
    CHECK(6 + 2 * (Bound(3, true) - 1) + 1 < SUN_COLOUR);
}

static_assert(Bound(3, true) == 2, "Bound is usable at compile time");
