#include "Engine/Source/Gxu/GlyphStyle.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace GlyphStyle {
    // 0 to 1, the same for the same place and seed.
    static float Random(int32_t x, int32_t y, uint32_t seed) {
        uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
    }

    // The same, smooth between points one apart.
    static float Noise(float x, float y, uint32_t seed) {
        float fx = std::floor(x);
        float fy = std::floor(y);
        int32_t ix = static_cast<int32_t>(fx);
        int32_t iy = static_cast<int32_t>(fy);
        float tx = x - fx;
        float ty = y - fy;
        tx = tx * tx * (3.0f - 2.0f * tx);
        ty = ty * ty * (3.0f - 2.0f * ty);
        float top = Random(ix, iy, seed) * (1.0f - tx) + Random(ix + 1, iy, seed) * tx;
        float bottom = Random(ix, iy + 1, seed) * (1.0f - tx) + Random(ix + 1, iy + 1, seed) * tx;
        return top * (1.0f - ty) + bottom * ty;
    }

    // The mean over a square 2 @p radius + 1 long.
    static Mask Blur(const Mask& in, int32_t radius) {
        Mask rows(in.width, in.height);
        Mask out(in.width, in.height);
        int32_t span = 2 * radius + 1;

        for (int32_t y = 0; y < in.height; y++) {
            int32_t sum = 0;

            for (int32_t x = -radius; x < in.width; x++) {
                sum += in.At(x + radius, y) - in.At(x - radius - 1, y);

                if (x >= 0) {
                    rows.texels[static_cast<size_t>(y) * in.width + x] = static_cast<uint8_t>(sum / span);
                }
            }
        }

        for (int32_t x = 0; x < in.width; x++) {
            int32_t sum = 0;

            for (int32_t y = -radius; y < in.height; y++) {
                sum += rows.At(x, y + radius) - rows.At(x, y - radius - 1);

                if (y >= 0) {
                    out.texels[static_cast<size_t>(y) * in.width + x] = static_cast<uint8_t>(sum / span);
                }
            }
        }

        return out;
    }

    int32_t Margin(Style style, uint32_t size) {
        switch (style) {
            case None:
            case Pixels:
            case Quill:
            case Carved:
            case Paper:
                return 0;
            case Spirit:
            case Glow:
                return size >= 20 ? 3 : 2;
            default:
                return 1;
        }
    }

    void Apply(Style style, const Mask& large, uint32_t size, uint32_t seed, Mask& alpha, Mask& shade) {
        const int32_t width = large.width;
        const int32_t height = large.height;
        const float s = static_cast<float>(size) / 16.0f;
        // Bold where a style takes marks away again, so that thin strokes stay whole.
        const Mask soft = Blur(large, std::max(1, static_cast<int32_t>(std::lround(1.5f * s))));
        const Mask wide = style == Spirit || style == Glow ? Blur(Blur(large, static_cast<int32_t>(4.0f + 2.0f * s)), 3) : Mask();
        std::vector<float> a(static_cast<size_t>(width) * height);
        std::vector<float> l(a.size(), 1.0f);

        for (int32_t y = 0; y < height; y++) {
            for (int32_t x = 0; x < width; x++) {
                const size_t i = static_cast<size_t>(y) * width + x;
                const float in = large.texels[i] / 255.0f;
                const float near = soft.texels[i] / 255.0f;
                const float fx = static_cast<float>(x);
                const float fy = static_cast<float>(y);
                float out = in;
                float light = 1.0f;

                switch (style) {
                    case Quill: {
                        float edge = Noise(fx / (2.5f * s), fy / (2.5f * s), seed);
                        float flow = Noise(fx / (9.0f * s), fy / (9.0f * s), seed + 7);
                        out = near > 0.26f + 0.42f * (edge - 0.40f) ? 1.0f : 0.0f;
                        light = 0.62f + 0.6f * flow;
                        out *= 0.85f + 0.3f * flow;
                        break;
                    }

                    case Spirit: {
                        float mist = Noise(fx / (7.0f * s), fy / (4.0f * s), seed);
                        float down = fy / height;
                        out = in * (1.0f - 0.85f * down * mist) + 0.9f * wide.texels[i] / 255.0f * (0.35f + 1.1f * mist);
                        break;
                    }

                    case Comic:
                        out = near > 0.22f ? 1.0f : 0.0f;
                        break;

                    case Oil: {
                        // Bristles along a stroke that falls to the right.
                        float along = fx * 0.8f + fy * 0.6f;
                        float across = fy * 0.8f - fx * 0.6f;
                        float bristle = Noise(along / (12.0f * s), across / (1.6f * s), seed);
                        out = near > 0.12f + 0.42f * bristle ? 1.0f : 0.0f;
                        light = 0.42f + 0.9f * bristle;
                        break;
                    }

                    case Carved: {
                        int32_t d = std::max(1, static_cast<int32_t>(std::lround(1.6f * s)));
                        float slope = (soft.At(x + d, y + d) - soft.At(x - d, y - d)) / 255.0f;
                        out = near > 0.36f ? 1.0f : 0.0f;
                        light = 0.84f + 0.8f * slope;
                        // A chip here and there.
                        if (Noise(fx / (3.0f * s), fy / (3.0f * s), seed) > 0.86f) {
                            light *= 0.55f;
                        }
                        break;
                    }

                    case Stitched: {
                        // Threads a shown pixel and a half high, each row slanted the other way.
                        int32_t row = static_cast<int32_t>(fy / (6.5f * s));
                        float across = fx + (row & 1 ? fy : -fy) * 0.8f;
                        float thread = std::fabs(std::fmod(across + 4096.0f, 6.0f * s) / (3.0f * s) - 1.0f);
                        float gap = std::fmod(fy, 6.5f * s) / (6.5f * s);
                        out = near > 0.22f ? 1.0f : 0.0f;
                        light = 0.45f + 0.65f * (1.0f - thread * thread);
                        light *= gap < 0.16f ? 0.6f : 1.0f;
                        break;
                    }

                    case Paper: {
                        // Straight edges: the glyph on a coarse grid, cut between its points.
                        float cell = 5.0f * s;
                        float gx = std::floor(fx / cell);
                        float gy = std::floor(fy / cell);
                        float tx = fx / cell - gx;
                        float ty = fy / cell - gy;
                        auto at = [&](float px, float py) { return soft.At(static_cast<int32_t>(px * cell), static_cast<int32_t>(py * cell)) / 255.0f; };
                        float cut = tx + ty < 1.0f ? at(gx, gy) * (1.0f - tx - ty) + at(gx + 1, gy) * tx + at(gx, gy + 1) * ty
                                                   : at(gx + 1, gy + 1) * (tx + ty - 1.0f) + at(gx, gy + 1) * (1.0f - tx) + at(gx + 1, gy) * (1.0f - ty);
                        out = 0.5f * cut + 0.5f * near > 0.36f ? 1.0f : 0.0f;
                        // The lower edge lies in its own shadow.
                        light = soft.At(x, y + static_cast<int32_t>(2.0f * s) + 1) < 70 ? 0.72f : 1.0f;
                        break;
                    }

                    case Glow:
                        out = std::max(in, std::min(1.0f, wide.texels[i] / 255.0f * 2.2f) * 0.7f);
                        light = 0.55f + 0.45f * in;
                        break;

                    case Frost: {
                        out = near > 0.32f ? 1.0f : 0.0f;
                        light = 0.9f;
                        // Icicles under what is above: some columns hang down further.
                        float drop = Random(static_cast<int32_t>(fx / (3.0f * s)), 0, seed);
                        int32_t length = drop > 0.45f ? static_cast<int32_t>((drop - 0.30f) * 13.0f * s) : 0;
                        float middle = std::fabs(std::fmod(fx, 3.0f * s) / (1.5f * s) - 1.0f);

                        for (int32_t up = 1; up <= length && out < 1.0f; up++) {
                            if (soft.At(x, y - up) > 82 && middle < 1.05f - static_cast<float>(up) / length) {
                                out = 0.8f;
                                light = 0.75f;
                            }
                        }

                        // Snow where nothing is above.
                        if (out == 1.0f && soft.At(x, y - static_cast<int32_t>(2.5f * s) - 1) < 40) {
                            light = 1.0f;
                        } else if (out == 1.0f) {
                            light = 0.70f + 0.25f * Noise(fx / (3.0f * s), fy / (3.0f * s), seed);
                        }
                        break;
                    }

                    default:
                        break;
                }

                a[i] = std::clamp(out, 0.0f, 1.0f);
                l[i] = std::clamp(light, 0.0f, 1.0f);
            }
        }

        alpha = Mask(width / SCALE, height / SCALE);
        shade = Mask(width / SCALE, height / SCALE);

        for (int32_t y = 0; y < alpha.height; y++) {
            for (int32_t x = 0; x < alpha.width; x++) {
                float cover = 0.0f;
                float light = 0.0f;

                for (int32_t j = 0; j < SCALE; j++) {
                    for (int32_t i = 0; i < SCALE; i++) {
                        size_t from = static_cast<size_t>(y * SCALE + j) * width + x * SCALE + i;
                        cover += a[from];
                        light += a[from] * l[from];
                    }
                }

                size_t to = static_cast<size_t>(y) * alpha.width + x;
                alpha.texels[to] = static_cast<uint8_t>(cover * 255.0f / (SCALE * SCALE) + 0.5f);
                shade.texels[to] = cover > 0.0f ? static_cast<uint8_t>(light / cover * 255.0f + 0.5f) : 255;
            }
        }
    }
}
