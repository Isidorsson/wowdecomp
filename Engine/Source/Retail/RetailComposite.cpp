#include "Engine/Source/Retail/RetailComposite.h"
#include <algorithm>
#include <cmath>

namespace Retail {

// A texel in 0 to 1: blue, green, red, alpha.
struct Colour {
    float b;
    float g;
    float r;
    float a;
};

static Colour ToColour(const Texel& t) {
    return { t.b / 255.0f, t.g / 255.0f, t.r / 255.0f, t.a / 255.0f };
}

static uint8_t ToByte(float value) {
    return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

static Texel ToTexel(const Colour& c) {
    return { ToByte(c.b), ToByte(c.g), ToByte(c.r), ToByte(c.a) };
}

static float Mix(float from, float to, float t) {
    return from + (to - from) * t;
}

// Bilinear, clamped at the edges, at u, v in 0 to 1 of the image.
static Colour Sample(const Image& image, float u, float v) {
    float x = std::clamp(u * image.width - 0.5f, 0.0f, float(image.width - 1));
    float y = std::clamp(v * image.height - 0.5f, 0.0f, float(image.height - 1));
    uint32_t x0 = static_cast<uint32_t>(x), y0 = static_cast<uint32_t>(y);
    uint32_t x1 = std::min(x0 + 1, image.width - 1), y1 = std::min(y0 + 1, image.height - 1);
    float fx = x - x0, fy = y - y0;
    Colour a = ToColour(image.At(x0, y0)), b = ToColour(image.At(x1, y0)), c = ToColour(image.At(x0, y1)), d = ToColour(image.At(x1, y1));
    auto at = [&](float Colour::*channel) { return Mix(Mix(a.*channel, b.*channel, fx), Mix(c.*channel, d.*channel, fx), fy); };
    return { at(&Colour::b), at(&Colour::g), at(&Colour::r), at(&Colour::a) };
}

static float OverlayChannel(float base, float blend) {
    return blend < 0.5f ? 2.0f * base * blend : 1.0f - 2.0f * (1.0f - base) * (1.0f - blend);
}

static float ScreenChannel(float base, float blend) {
    return 1.0f - (1.0f - base) * (1.0f - blend);
}

// Source over destination by the source's alpha, the alpha channel blended the same way (GL SRC_ALPHA,
// ONE_MINUS_SRC_ALPHA), or accumulated (ONE, ONE_MINUS_SRC_ALPHA) for straight alpha.
static Colour Over(const Colour& src, const Colour& dst, bool straightAlpha) {
    float a = src.a;
    float alpha = straightAlpha ? a + dst.a * (1.0f - a) : a * a + dst.a * (1.0f - a);
    return { src.b * a + dst.b * (1.0f - a), src.g * a + dst.g * (1.0f - a), src.r * a + dst.r * (1.0f - a), alpha };
}

// The layer's colour as wow.export's shader makes it for the mode, before it is blended over what is below.
static Colour Shade(const Colour& layer, const Colour& below, uint32_t blend) {
    switch (blend) {
        case BLEND_MULTIPLY:
            return { below.b * layer.b, below.g * layer.g, below.r * layer.r, below.a * layer.a };
        case BLEND_OVERLAY:
            return { OverlayChannel(below.b, layer.b), OverlayChannel(below.g, layer.g), OverlayChannel(below.r, layer.r), layer.a };
        case BLEND_SCREEN:
            return { ScreenChannel(below.b, layer.b), ScreenChannel(below.g, layer.g), ScreenChannel(below.r, layer.r), layer.a };
        default:
            return layer;
    }
}

static Colour BlendTexel(const Colour& layer, const Colour& below, uint32_t blend) {
    if (blend == BLEND_BLIT || blend == 0) {
        return layer;
    }
    return Over(Shade(layer, below, blend), below, blend == BLEND_ALPHA_STRAIGHT);
}

static void Draw(Image& out, const CompositeLayer& layer) {
    const Image& image = *layer.image;
    uint32_t right = std::min(out.width, layer.rect.x + layer.rect.width);
    uint32_t bottom = std::min(out.height, layer.rect.y + layer.rect.height);
    for (uint32_t y = layer.rect.y; y < bottom; y++) {
        float v = (y - layer.rect.y + 0.5f) / layer.rect.height;
        for (uint32_t x = layer.rect.x; x < right; x++) {
            float u = (x - layer.rect.x + 0.5f) / layer.rect.width;
            Texel& texel = out.texels[size_t(y) * out.width + x];
            texel = ToTexel(BlendTexel(Sample(image, u, v), ToColour(texel), layer.blend));
        }
    }
}

void MakeOpaque(Image& image) {
    for (Texel& texel : image.texels) {
        texel.a = 255;
    }
}

Image Compose(uint32_t width, uint32_t height, const std::vector<CompositeLayer>& layers) {
    Image out;
    out.width = width;
    out.height = height;
    out.texels.assign(size_t(width) * height, Texel { 0, 0, 0, 0 });
    for (const CompositeLayer& layer : layers) {
        if (layer.image && layer.image->width && layer.image->height && layer.rect.width && layer.rect.height) {
            Draw(out, layer);
        }
    }
    return out;
}

}
