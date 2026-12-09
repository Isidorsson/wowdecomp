#include <set>
#include <string>
#include "Engine/Source/Model2/M2EdgeFadeRule.h"
#include "Tools/Tests/Check.h"

// The edge fade's draw rules: which stock programs it stands in for, which of its programs a permutation takes, and how
// a batch's blend takes the fade.

using namespace M2EdgeFadeRule;

TEST(edge_fade_stands_in_for_the_stock_vertex_programs) {
    const char* pixel = nullptr;
    CHECK(KindOf("Diffuse_T1Combiners_Mod", &pixel) == KIND_T1);
    CHECK(std::string(pixel) == "Combiners_Mod");
    CHECK(KindOf("Diffuse_T1_T2Combiners_Mod_Mod2x", &pixel) == KIND_T1_T2);
    CHECK(std::string(pixel) == "Combiners_Mod_Mod2x");
    CHECK(KindOf("Diffuse_EnvCombiners_Mod", &pixel) == KIND_ENV);
    CHECK(KindOf("Diffuse_T1_EnvCombiners_Opaque_AddAlpha", &pixel) == KIND_NONE);
    CHECK(KindOf("Diffuse_T2Combiners_Mod", &pixel) == KIND_NONE);
    CHECK(KindOf("M2ParticleLayers", &pixel) == KIND_NONE);
}

TEST(edge_fade_takes_a_program_for_every_distinct_permutation) {
    std::set<uint32_t> programs;
    for (uint32_t permutation = 0; permutation < 90; permutation++) {
        programs.insert(ProgramIndex(permutation));
    }
    CHECK(programs.size() == PROGRAMS);
    CHECK(*programs.rbegin() == PROGRAMS - 1);

    // Unlit with local lights draws as unlit; lit takes its lights; four influences under three shadow maps is last.
    CHECK(ProgramIndex(0 + 2 * 3) == ProgramIndex(0));
    CHECK(ProgramIndex(1 + 2 * 3) == 4);
    CHECK(ProgramIndex(1 + 2 * (4 + 5 * (2 + 3 * 2))) == PROGRAMS - 1);
}

TEST(edge_fade_takes_the_alpha_or_the_colour_by_the_blend) {
    M2EdgeFade::Fade fade;
    fade.effect = 21;
    fade.start = 0.385f;
    fade.scale = 2.985f;
    fade.exponent = 1.22f;

    const Rows alpha = RowsOf(fade, GxBlend_Alpha, MODE_ON);
    CHECK(alpha.share[0] == 1.0f && alpha.share[1] == 0.0f);
    CHECK(alpha.fade[0] == 0.385f && alpha.fade[1] == 2.985f && alpha.fade[2] == 1.22f);

    const Rows added = RowsOf(fade, GxBlend_NoAlphaAdd, MODE_ON);
    CHECK(added.share[0] == 1.0f && added.share[1] == 1.0f);

    CHECK(RowsOf(fade, GxBlend_Mod, MODE_ON).share[0] == 0.0f);
    CHECK(RowsOf(fade, GxBlend_Opaque, MODE_ON).share[0] == 0.0f);
    CHECK(RowsOf(fade, GxBlend_Alpha, MODE_OFF).share[0] == 0.0f);
}

TEST(edge_fade_records_only_leaves_the_older_curve_unfaded) {
    M2EdgeFade::Fade legacy = M2EdgeFade::LegacyFade(19);
    CHECK(RowsOf(legacy, GxBlend_Add, MODE_ON).share[0] == 1.0f);
    CHECK(RowsOf(legacy, GxBlend_Add, MODE_RECORDS).share[0] == 0.0f);
    CHECK(Clamped(7) == MODE_OFF);
}
