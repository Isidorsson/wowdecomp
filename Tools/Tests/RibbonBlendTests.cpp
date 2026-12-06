#include "Engine/Source/Services/RibbonBlend.h"
#include "Tools/Tests/Check.h"

// Retail ribbons of an opaque material whose texture has alpha: drawn additive, without writing depth.

TEST(ribbon_blend_draws_a_retail_opaque_ribbon_of_alpha_additive) {
    RibbonBlend::Draw draw = RibbonBlend::For(GxBlend_Opaque, 1, 8, true);

    CHECK(draw.blend == GxBlend_Add);
    CHECK(draw.depthWrite == 0);
}

TEST(ribbon_blend_keeps_an_opaque_ribbon_without_alpha) {
    RibbonBlend::Draw draw = RibbonBlend::For(GxBlend_Opaque, 1, 0, true);

    CHECK(draw.blend == GxBlend_Opaque);
    CHECK(draw.depthWrite == 1);
}

TEST(ribbon_blend_keeps_the_clients_own_ribbons) {
    RibbonBlend::Draw draw = RibbonBlend::For(GxBlend_Opaque, 1, 8, false);

    CHECK(draw.blend == GxBlend_Opaque);
    CHECK(draw.depthWrite == 1);
}

TEST(ribbon_blend_leaves_blended_ribbons_alone) {
    const uint32_t blends[] = { GxBlend_AlphaKey, GxBlend_Alpha, GxBlend_Add, GxBlend_NoAlphaAdd, GxBlend_BlendAdd };

    for (uint32_t blend : blends) {
        RibbonBlend::Draw draw = RibbonBlend::For(blend, 1, 8, true);
        CHECK(draw.blend == blend);
        CHECK(draw.depthWrite == 1);
    }
}
