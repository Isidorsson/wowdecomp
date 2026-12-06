#include "Engine/Source/Services/ParticleFade.h"
#include "Tools/Tests/Check.h"

// A fading model's blend-add particles: their draw takes the faded blend, the fade as the device's blend factor.

TEST(particle_fade_takes_the_faded_blend_under_a_fade) {
    ParticleFade::State state = ParticleFade::StateFor(GxBlend_BlendAdd, 0.5f, true);

    CHECK(state.blend == GxBlend_BlendAddFaded);
    CHECK(state.factor == 0.5f);
}

TEST(particle_fade_keeps_blend_add_at_full_alpha) {
    ParticleFade::State state = ParticleFade::StateFor(GxBlend_BlendAdd, 1.0f, true);

    CHECK(state.blend == GxBlend_BlendAdd);
    CHECK(ParticleFade::StateFor(GxBlend_BlendAdd, 2.0f, true).blend == GxBlend_BlendAdd);
}

TEST(particle_fade_clamps_a_negative_fade_to_no_colour) {
    ParticleFade::State state = ParticleFade::StateFor(GxBlend_BlendAdd, -1.0f, true);

    CHECK(state.blend == GxBlend_BlendAddFaded);
    CHECK(state.factor == 0.0f);
}

TEST(particle_fade_keeps_blend_add_without_a_blend_factor) {
    CHECK(ParticleFade::StateFor(GxBlend_BlendAdd, 0.5f, false).blend == GxBlend_BlendAdd);
}

TEST(particle_fade_leaves_other_blends_alone) {
    const uint32_t blends[] = { GxBlend_Opaque, GxBlend_AlphaKey, GxBlend_Alpha, GxBlend_Add, GxBlend_Mod, GxBlend_Mod2x, GxBlend_NoAlphaAdd };

    for (uint32_t blend : blends) {
        CHECK(ParticleFade::StateFor(blend, 0.5f, true).blend == blend);
        CHECK(ParticleFade::StateFor(blend, 0.0f, true).blend == blend);
    }
}

TEST(particle_fade_batches_blend_add_emitters_of_one_fade_only) {
    CHECK(ParticleFade::SameDraw(GxBlend_BlendAdd, 0.5f, 0.5f));
    CHECK(!ParticleFade::SameDraw(GxBlend_BlendAdd, 0.5f, 1.0f));
    CHECK(ParticleFade::SameDraw(GxBlend_BlendAdd, 1.0f, 3.0f));
    CHECK(ParticleFade::SameDraw(GxBlend_Add, 0.5f, 1.0f));
}
