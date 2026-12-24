#ifndef ENGINE_SOURCE_GXU_GLYPHSTYLE_H
#define ENGINE_SOURCE_GXU_GLYPHSTYLE_H

#include <cstdint>
#include <vector>

// Not in the original: letters in the manner of a look of the world (WoW/Source/Ui/WorldFrame_Look.h). A glyph comes in
// four times as large as it is shown, is changed there, and is made small again, so small text keeps some of it.
namespace GlyphStyle {
    enum Style : uint32_t {
        None = 0,
        Pixels,  // hard square pixels: not Apply but IGxuFontGlyphPixelate draws them
        Quill,   // ink that runs dry and pools, rough edges
        Spirit,  // pale, thinning into mist
        Comic,   // bold, with hard edges
        Oil,     // brush strokes
        Carved,  // cut in stone: lit above, dark below
        Stitched, // rows of slanted threads
        Paper,   // cut with scissors: straight edges
        Glow,    // a bright line in its own light
        Frost,   // icicles, and snow on top
    };

    const int32_t SCALE = 4;

    // Coverage, 0 to 255, by rows.
    struct Mask {
        int32_t width = 0;
        int32_t height = 0;
        std::vector<uint8_t> texels;

        Mask() = default;
        Mask(int32_t w, int32_t h) : width(w), height(h), texels(static_cast<size_t>(w) * h) {}
        uint8_t At(int32_t x, int32_t y) const { return x < 0 || y < 0 || x >= width || y >= height ? 0 : texels[static_cast<size_t>(y) * width + x]; }
    };

    // How far a style reaches past the glyph, in shown pixels, for text @p size pixels high.
    int32_t Margin(Style style, uint32_t size);

    // The glyph @p large, its margin around it included, as @p alpha and @p shade a quarter as long. Shade is how light
    // the text's own colour is there. @p seed makes two letters differ.
    void Apply(Style style, const Mask& large, uint32_t size, uint32_t seed, Mask& alpha, Mask& shade);
}

// Every text in @p style; text takes the same room in all of them. @p pixels is for the style Pixels:
// a font is drawn at least that many high, so larger text has larger ones.
void GxuFontSetStyle(GlyphStyle::Style style, uint32_t pixels);

#endif
