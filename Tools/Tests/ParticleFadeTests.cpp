#include "Engine/Source/Services/ParticleFade.h"
#include "Tools/Tests/Check.h"

// A fading model's particles: blend add draws the colour unscaled by the alpha, so the fade scales the colour too.

static bool Same(const CImVector& a, const CImVector& b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

static const CImVector GLOW(200, 100, 50, 128);  // b, g, r, a

TEST(particle_fade_halves_a_blend_add_colour_at_half_alpha) {
    CImVector faded = ParticleFade::Apply(GLOW, GxBlend_BlendAdd, 0.5f);

    CHECK(faded.b == 100 && faded.g == 50 && faded.r == 25);
}

TEST(particle_fade_keeps_the_alpha_byte) {
    CHECK(ParticleFade::Apply(GLOW, GxBlend_BlendAdd, 0.5f).a == GLOW.a);
}

TEST(particle_fade_at_full_alpha_keeps_the_colour) {
    CHECK(Same(ParticleFade::Apply(GLOW, GxBlend_BlendAdd, 1.0f), GLOW));
    CHECK(Same(ParticleFade::Apply(CImVector(255, 255, 255, 255), GxBlend_BlendAdd, 1.0f), CImVector(255, 255, 255, 255)));
}

TEST(particle_fade_at_no_alpha_is_black) {
    CImVector faded = ParticleFade::Apply(GLOW, GxBlend_BlendAdd, 0.0f);

    CHECK(faded.r == 0 && faded.g == 0 && faded.b == 0);
}

TEST(particle_fade_clamps_the_scale) {
    CHECK(Same(ParticleFade::Apply(GLOW, GxBlend_BlendAdd, 2.0f), GLOW));
    CImVector below = ParticleFade::Apply(GLOW, GxBlend_BlendAdd, -1.0f);
    CHECK(below.r == 0 && below.g == 0 && below.b == 0);
}

TEST(particle_fade_leaves_other_blends_alone) {
    const uint32_t blends[] = { GxBlend_Opaque, GxBlend_AlphaKey, GxBlend_Alpha, GxBlend_Add, GxBlend_Mod, GxBlend_Mod2x, GxBlend_NoAlphaAdd };

    for (uint32_t blend : blends) {
        CHECK(Same(ParticleFade::Apply(GLOW, blend, 0.5f), GLOW));
        CHECK(Same(ParticleFade::Apply(GLOW, blend, 0.0f), GLOW));
    }
}
