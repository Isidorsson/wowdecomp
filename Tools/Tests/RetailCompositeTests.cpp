#include <cstdlib>
#include "Engine/Source/Retail/RetailComposite.h"
#include "Tools/Tests/Check.h"

using Retail::CompositeLayer;
using Retail::Compose;
using Retail::Image;
using Retail::Texel;

// P1: retail's character texture composition, per blend mode. Texels are b, g, r, a.

static Image Solid(uint32_t width, uint32_t height, Texel texel) {
    Image image;
    image.width = width;
    image.height = height;
    image.texels.assign(size_t(width) * height, texel);
    return image;
}

static bool Near(const Texel& texel, int b, int g, int r, int a) {
    return std::abs(texel.b - b) <= 1 && std::abs(texel.g - g) <= 1 && std::abs(texel.r - r) <= 1 && std::abs(texel.a - a) <= 1;
}

// One texel: base drawn by blit, then layer by mode.
static Texel Blend(Texel base, Texel layer, uint32_t mode) {
    Image below = Solid(1, 1, base);
    Image above = Solid(1, 1, layer);
    Image out = Compose(1, 1, { { &below, { 0, 0, 1, 1 }, Retail::BLEND_BLIT }, { &above, { 0, 0, 1, 1 }, mode } });
    return out.texels.empty() ? Texel {} : out.texels[0];
}

TEST(ComposeStartsTransparentBlack) {
    Image out = Compose(2, 2, {});
    CHECK(out.width == 2 && out.height == 2 && out.texels.size() == 4);
    CHECK(!out.texels.empty() && Near(out.texels[0], 0, 0, 0, 0));
}

TEST(ComposeBlitsALayerIntoItsRectOnly) {
    Image red = Solid(2, 2, { 0, 0, 255, 255 });
    Image out = Compose(4, 2, { { &red, { 2, 0, 2, 2 }, Retail::BLEND_BLIT } });

    CHECK(out.texels.size() == 8 && Near(out.At(0, 0), 0, 0, 0, 0) && Near(out.At(1, 1), 0, 0, 0, 0));
    CHECK(out.texels.size() == 8 && Near(out.At(2, 0), 0, 0, 255, 255) && Near(out.At(3, 1), 0, 0, 255, 255));
}

TEST(ComposeScalesALayerToItsRect) {
    Image green = Solid(1, 1, { 0, 255, 0, 255 });
    Image out = Compose(4, 2, { { &green, { 0, 0, 4, 2 }, Retail::BLEND_BLIT } });

    CHECK(out.texels.size() == 8 && Near(out.At(0, 0), 0, 255, 0, 255) && Near(out.At(3, 1), 0, 255, 0, 255));
}

TEST(ComposeResamplesBilinearly) {
    Image ramp;
    ramp.width = 2;
    ramp.height = 1;
    ramp.texels = { { 0, 0, 0, 255 }, { 0, 0, 200, 255 } };
    Image out = Compose(4, 1, { { &ramp, { 0, 0, 4, 1 }, Retail::BLEND_BLIT } });

    // Texel centres 0.5, 1.5, 2.5, 3.5 of 4 sample the 2-texel ramp at -0.25, 0.25, 0.75, 1.25 (clamped).
    CHECK(out.texels.size() == 4 && Near(out.At(0, 0), 0, 0, 0, 255) && Near(out.At(1, 0), 0, 0, 50, 255) && Near(out.At(2, 0), 0, 0, 150, 255)
        && Near(out.At(3, 0), 0, 0, 200, 255));
}

TEST(ComposeBlitKeepsTheLayersAlpha) {
    CHECK(Near(Blend({ 255, 0, 0, 255 }, { 0, 0, 255, 100 }, Retail::BLEND_BLIT), 0, 0, 255, 100));
}

TEST(ComposeAlphaBlendsColourAndAlphaByTheLayersAlpha) {
    // a = 128 / 255: colour 0.502 red over blue; alpha 0.502 * 0.502 + 1 * 0.498 = 0.750.
    CHECK(Near(Blend({ 255, 0, 0, 255 }, { 0, 0, 255, 128 }, Retail::BLEND_ALPHA), 127, 0, 128, 191));
}

TEST(ComposeAlphaStraightAccumulatesAlpha) {
    CHECK(Near(Blend({ 255, 0, 0, 255 }, { 0, 0, 255, 128 }, Retail::BLEND_ALPHA_STRAIGHT), 127, 0, 128, 255));
    CHECK(Near(Blend({ 255, 0, 0, 0 }, { 0, 0, 255, 128 }, Retail::BLEND_ALPHA_STRAIGHT), 127, 0, 128, 128));
}

TEST(ComposeMultipliesBelowByTheLayer) {
    // (50, 100, 200) * (0, 1, 0.502) = (0, 100, 100); the product's alpha is 1, so it replaces what is below.
    CHECK(Near(Blend({ 50, 100, 200, 255 }, { 0, 255, 128, 255 }, Retail::BLEND_MULTIPLY), 0, 100, 100, 255));
}

TEST(ComposeScreensTheLayerOnBelow) {
    // 1 - (1 - 0.392)^2 = 0.630.
    CHECK(Near(Blend({ 100, 100, 100, 255 }, { 100, 100, 100, 255 }, Retail::BLEND_SCREEN), 161, 161, 161, 255));
}

TEST(ComposeOverlaysByTheLayersBrightness) {
    // Light layer (0.784): 1 - 2 (1 - 0.392)(1 - 0.784) = 0.737. Dark layer (0.196): 2 * 0.392 * 0.196 = 0.154.
    CHECK(Near(Blend({ 100, 100, 100, 255 }, { 200, 200, 200, 255 }, Retail::BLEND_OVERLAY), 188, 188, 188, 255));
    CHECK(Near(Blend({ 100, 100, 100, 255 }, { 50, 50, 50, 255 }, Retail::BLEND_OVERLAY), 39, 39, 39, 255));
}

TEST(ComposeOverlayAndScreenBlendOverByTheLayersAlpha) {
    // Screen of 100 on 100 is 161; at alpha 0.502 it lands halfway between 100 and 161.
    CHECK(Near(Blend({ 100, 100, 100, 255 }, { 100, 100, 100, 128 }, Retail::BLEND_SCREEN), 131, 131, 131, 191));
}

TEST(ComposeTreatsAnUnnamedModeAsAlphaBlend) {
    CHECK(Near(Blend({ 255, 0, 0, 255 }, { 0, 0, 255, 128 }, 16), 127, 0, 128, 191));
}

TEST(ComposeDrawsLayersInOrder) {
    Image red = Solid(1, 1, { 0, 0, 255, 255 });
    Image blue = Solid(1, 1, { 255, 0, 0, 255 });
    Image out = Compose(1, 1, { { &red, { 0, 0, 1, 1 }, Retail::BLEND_BLIT }, { &blue, { 0, 0, 1, 1 }, Retail::BLEND_BLIT } });

    CHECK(out.texels.size() == 1 && Near(out.texels[0], 255, 0, 0, 255));
}

TEST(ComposeClipsARectPastTheEdge) {
    Image red = Solid(2, 2, { 0, 0, 255, 255 });
    Image out = Compose(2, 2, { { &red, { 1, 1, 4, 4 }, Retail::BLEND_BLIT }, { nullptr, { 0, 0, 2, 2 }, Retail::BLEND_BLIT } });

    CHECK(out.texels.size() == 4 && Near(out.At(0, 0), 0, 0, 0, 0) && Near(out.At(1, 1), 0, 0, 255, 255));
}

TEST(OpaqueKeepsTheColourAndFillsTheAlpha) {
    // A half-alpha edge over opaque skin leaves alpha 191, which an alpha-keyed body drops.
    Texel edge = Blend({ 0, 0, 255, 255 }, { 255, 0, 0, 128 }, Retail::BLEND_ALPHA);
    Image skin = Solid(1, 1, edge);

    Retail::MakeOpaque(skin);

    CHECK(edge.a < 224);
    CHECK(skin.texels[0].a == 255 && skin.texels[0].b == edge.b && skin.texels[0].r == edge.r);
}
