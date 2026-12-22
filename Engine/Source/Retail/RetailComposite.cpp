#include "Engine/Source/Retail/RetailComposite.h"
#include <algorithm>
#include <array>

namespace Retail {

// The functions run for every texel say inline: the RelWithDebInfo build inlines no others (/Ob1), which doubles the time.

// A texel in 0 to 1: blue, green, red, alpha.
struct Colour {
    float b;
    float g;
    float r;
    float a;
};

static const std::array<float, 256> s_unit = [] {
    std::array<float, 256> unit;
    for (size_t i = 0; i < unit.size(); i++) {
        unit[i] = i / 255.0f;
    }
    return unit;
}();

static inline Colour ToColour(const Texel& t) {
    return { s_unit[t.b], s_unit[t.g], s_unit[t.r], s_unit[t.a] };
}

// Rounded by hand: std::lround is a library call here, and took most of a skin's time.
static inline uint8_t ToByte(float value) {
    return static_cast<uint8_t>(static_cast<int32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f));
}

static inline Texel ToTexel(const Colour& c) {
    return { ToByte(c.b), ToByte(c.g), ToByte(c.r), ToByte(c.a) };
}

static inline float Mix(float from, float to, float t) {
    return from + (to - from) * t;
}

// Where the texels of one axis of a rect sample the image: the two neighbours and the way from the first to the second.
struct Sample {
    uint32_t first;
    uint32_t second;
    float t;
};

// Texel centres, clamped at the edges.
static std::vector<Sample> SamplesOf(uint32_t count, uint32_t length, uint32_t size) {
    std::vector<Sample> samples(count);
    for (uint32_t i = 0; i < count; i++) {
        float at = std::clamp((i + 0.5f) / length * size - 0.5f, 0.0f, float(size - 1));
        uint32_t first = static_cast<uint32_t>(at);
        samples[i] = { first, std::min(first + 1, size - 1), at - first };
    }
    return samples;
}

// Bilinear between four texels.
static inline Colour Mix4(const Colour& a, const Colour& b, const Colour& c, const Colour& d, float fx, float fy) {
    return { Mix(Mix(a.b, b.b, fx), Mix(c.b, d.b, fx), fy), Mix(Mix(a.g, b.g, fx), Mix(c.g, d.g, fx), fy),
        Mix(Mix(a.r, b.r, fx), Mix(c.r, d.r, fx), fy), Mix(Mix(a.a, b.a, fx), Mix(c.a, d.a, fx), fy) };
}

static inline float OverlayChannel(float base, float blend) {
    return blend < 0.5f ? 2.0f * base * blend : 1.0f - 2.0f * (1.0f - base) * (1.0f - blend);
}

static inline float ScreenChannel(float base, float blend) {
    return 1.0f - (1.0f - base) * (1.0f - blend);
}

// Source over destination by the source's alpha, the alpha channel blended the same way (GL SRC_ALPHA,
// ONE_MINUS_SRC_ALPHA), or accumulated (ONE, ONE_MINUS_SRC_ALPHA) for straight alpha.
static inline Colour Over(const Colour& src, const Colour& dst, bool straightAlpha) {
    float a = src.a;
    float alpha = straightAlpha ? a + dst.a * (1.0f - a) : a * a + dst.a * (1.0f - a);
    return { src.b * a + dst.b * (1.0f - a), src.g * a + dst.g * (1.0f - a), src.r * a + dst.r * (1.0f - a), alpha };
}

// The layer's colour as wow.export's shader makes it for the mode, before it is blended over what is below.
static inline Colour Shade(const Colour& layer, const Colour& below, uint32_t blend) {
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

static inline bool IsBlit(uint32_t blend) {
    return blend == BLEND_BLIT || blend == 0;
}

// A layer texel with no alpha leaves what is below in every mode but the blit.
static inline void BlendInto(Texel& texel, const Colour& layer, uint32_t blend) {
    if (IsBlit(blend)) {
        texel = ToTexel(layer);
    } else if (layer.a > 0.0f) {
        Colour below = ToColour(texel);
        texel = ToTexel(Over(Shade(layer, below, blend), below, blend == BLEND_ALPHA_STRAIGHT));
    }
}

// A layer of its rect's size, which most of a skin is, needs no sampling.
static void DrawUnscaled(Image& out, const CompositeLayer& layer, uint32_t width, uint32_t height) {
    for (uint32_t y = 0; y < height; y++) {
        const Texel* from = &layer.image->texels[size_t(y) * layer.image->width];
        Texel* to = &out.texels[size_t(layer.rect.y + y) * out.width + layer.rect.x];
        if (IsBlit(layer.blend)) {
            std::copy(from, from + width, to);
            continue;
        }
        for (uint32_t x = 0; x < width; x++) {
            if (from[x].a) {
                BlendInto(to[x], ToColour(from[x]), layer.blend);
            }
        }
    }
}

static void DrawScaled(Image& out, const CompositeLayer& layer, uint32_t width, uint32_t height) {
    const Image& image = *layer.image;
    std::vector<Sample> columns = SamplesOf(width, layer.rect.width, image.width);
    std::vector<Sample> rows = SamplesOf(height, layer.rect.height, image.height);
    for (uint32_t y = 0; y < height; y++) {
        const Texel* top = &image.texels[size_t(rows[y].first) * image.width];
        const Texel* bottom = &image.texels[size_t(rows[y].second) * image.width];
        Texel* to = &out.texels[size_t(layer.rect.y + y) * out.width + layer.rect.x];
        for (uint32_t x = 0; x < width; x++) {
            const Sample& at = columns[x];
            Colour colour = Mix4(ToColour(top[at.first]), ToColour(top[at.second]), ToColour(bottom[at.first]), ToColour(bottom[at.second]), at.t, rows[y].t);
            BlendInto(to[x], colour, layer.blend);
        }
    }
}

static void Draw(Image& out, const CompositeLayer& layer) {
    if (layer.rect.x >= out.width || layer.rect.y >= out.height) {
        return;
    }
    uint32_t width = std::min(layer.rect.width, out.width - layer.rect.x);
    uint32_t height = std::min(layer.rect.height, out.height - layer.rect.y);
    if (layer.image->width == layer.rect.width && layer.image->height == layer.rect.height) {
        DrawUnscaled(out, layer, width, height);
    } else {
        DrawScaled(out, layer, width, height);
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
