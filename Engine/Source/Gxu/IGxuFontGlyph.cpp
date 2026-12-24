#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "Engine/Source/Gxu/IGxuFontGlyph.h"
#include "Engine/Source/Gxu/GxuFontMiscClasses.h"
#include "Engine/Source/Storm/H/storm.h"

// VERIFY: fff26b99 manual
// OFFSET: 0x006C8C10
static int32_t FREETYPE_RenderGlyph(FT_Face face, uint32_t code, bool monochrome) {
    FT_UInt index = FT_Get_Char_Index(face, code);

    if (!index || FT_Load_Glyph(face, index, monochrome ? FT_LOAD_LINEAR_DESIGN | FT_LOAD_PEDANTIC | FT_LOAD_CROP_BITMAP | FT_LOAD_NO_HINTING : FT_LOAD_LINEAR_DESIGN | FT_LOAD_PEDANTIC | FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING)) {
        return 0;
    }

    return FT_Render_Glyph(face->glyph, static_cast<FT_Render_Mode>(monochrome)) == FT_Err_Ok;
}

// VERIFY: d81e8b25 manual
// OFFSET: 0x006C8C60
static void CalculateYOffset(uint32_t pixelSize, int32_t baseline, FT_Face face, uint32_t glyphHeight, int32_t* yOffset, uint32_t* yStart) {
    int32_t offset = 0;
    int32_t start;

    if (glyphHeight <= pixelSize) {
        int32_t top = face->glyph->bitmap_top;

        if (top <= baseline) {
            start = baseline - top;
        } else {
            start = 0;
            offset = top - baseline;
        }
    } else {
        start = 0;
    }

    start = start <= 0 ? 0 : start;

    int32_t available = pixelSize - glyphHeight;

    if (available >= start) {
        *yOffset = offset;
        *yStart = start;
    } else {
        *yOffset = pixelSize - start - glyphHeight;
        *yStart = pixelSize - glyphHeight;
    }
}

// VERIFY: 86715750 manual
// OFFSET: 0x006C8CC0
bool IGxuFontGlyphRenderGlyph(FT_Face face, uint32_t pixelSize, uint32_t code, uint32_t baseline, GLYPHBITMAPDATA* dataPtr, int32_t monochrome, uint32_t padding) {
    if (!face || !pixelSize || !dataPtr) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return false;
    }

    if (!FT_Get_Char_Index(face, code)) {
        return false;
    }

    if (!FREETYPE_RenderGlyph(face, code, monochrome != 0)) {
        return false;
    }

    uint32_t width = face->glyph->bitmap.width;
    uint32_t height = pixelSize >= static_cast<uint32_t>(face->glyph->bitmap.rows) ? face->glyph->bitmap.rows : pixelSize;
    int32_t pitch = face->glyph->bitmap.pitch;
    uint32_t size = pitch * face->glyph->bitmap.rows;
    const uint8_t* source = face->glyph->bitmap.buffer;
    uint32_t dataPitch = pitch;
    int32_t placeholder = 0;

    if (!width || !height || !source || !pitch || !size) {
        width = (pixelSize + 3) >> 2;
        height = pixelSize;

        if (!width) {
            width = pixelSize;
        }

        if (monochrome) {
            dataPitch = (width + 7) & ~7;
        } else {
            dataPitch = width;
        }

        size = pixelSize * dataPitch;
        placeholder = 1;
    }

    void* data = SMemAlloc(size, __FILE__, __LINE__, 0);

    if (data) {
        memset(data, 0, size);
    }

    if (source) {
        memcpy(data, source, size);
    }

    dataPtr->m_glyphCellWidth = width + padding;
    dataPtr->m_dataSize = size;
    dataPtr->m_glyphPitch = dataPitch;
    dataPtr->m_data = data;
    dataPtr->m_glyphWidth = width;
    dataPtr->m_glyphHeight = height;
    dataPtr->m_glyphAdvance = (face->glyph->metrics.horiAdvance / 64) + 1.0;
    dataPtr->m_yOffset = 0;
    dataPtr->m_yStart = 0;
    dataPtr->m_glyphBearing = face->glyph->metrics.horiBearingX * (1.0 / 64.0);
    dataPtr->m_shades = 0;
    dataPtr->m_plainBearing = dataPtr->m_glyphBearing;
    dataPtr->m_plainCellWidth = dataPtr->m_glyphCellWidth;

    if (width && data && !placeholder) {
        CalculateYOffset(pixelSize, baseline, face, height, &dataPtr->m_yOffset, &dataPtr->m_yStart);
    }

    return true;
}

void IGxuFontGlyphPixelate(FT_Face face, uint32_t pixelSize, uint32_t block, uint32_t code, uint32_t baseline, GLYPHBITMAPDATA* data, bool monochrome, uint32_t padding) {
    // Drawn small by the font library, which keeps thin strokes whole, and each of its pixels made a block.
    if (FT_Set_Pixel_Sizes(face, (pixelSize + block / 2) / block, 0) != FT_Err_Ok || !FREETYPE_RenderGlyph(face, code, true)) {
        return;
    }

    const FT_Bitmap& small = face->glyph->bitmap;

    if (small.pixel_mode != ft_pixel_mode_mono || !small.buffer || small.width <= 0 || small.rows <= 0 || small.pitch <= 0) {
        return;
    }

    uint32_t width = small.width * block;
    uint32_t height = small.rows * block < pixelSize ? small.rows * block : pixelSize;
    uint32_t pitch = monochrome ? (width + 7) / 8 : width;
    uint32_t size = pitch * height;
    uint8_t* pixels = static_cast<uint8_t*>(SMemAlloc(size, __FILE__, __LINE__, 0));

    if (!pixels) {
        return;
    }

    memset(pixels, 0, size);

    for (uint32_t y = 0; y < height; y++) {
        const uint8_t* source = small.buffer + y / block * small.pitch;

        for (uint32_t x = 0; x < width; x++) {
            uint32_t column = x / block;

            if (!((source[column >> 3] >> (7 - (column & 7))) & 1)) {
                continue;
            }

            if (monochrome) {
                pixels[y * pitch + (x >> 3)] |= 0x80 >> (x & 7);
            } else {
                pixels[y * pitch + x] = 0xFF;
            }
        }
    }

    SMemFree(data->m_data, __FILE__, __LINE__, 0);
    data->m_data = pixels;
    data->m_dataSize = size;
    data->m_glyphPitch = pitch;
    data->m_glyphWidth = width;
    data->m_glyphHeight = height;
    data->m_glyphCellWidth = width + padding;
    data->m_glyphBearing = static_cast<float>(face->glyph->bitmap_left * static_cast<int32_t>(block));
    data->m_yOffset = 0;
    data->m_yStart = 0;
    face->glyph->bitmap_top *= static_cast<int32_t>(block); // read below, in the text's own pixels
    CalculateYOffset(pixelSize, baseline, face, height, &data->m_yOffset, &data->m_yStart);
}

void IGxuFontGlyphStyled(FT_Face face, uint32_t pixelSize, GlyphStyle::Style style, uint32_t code, uint32_t baseline, GLYPHBITMAPDATA* data, bool outlined, uint32_t padding) {
    using GlyphStyle::Mask;
    const int32_t scale = GlyphStyle::SCALE;

    if (FT_Set_Pixel_Sizes(face, pixelSize * scale, 0) != FT_Err_Ok || !FREETYPE_RenderGlyph(face, code, false)) {
        return;
    }

    const FT_Bitmap& large = face->glyph->bitmap;

    if (large.pixel_mode != ft_pixel_mode_grays || !large.buffer || large.width <= 0 || large.rows <= 0 || large.pitch <= 0) {
        return;
    }

    // The whole cell, so that a style can hang down or rise from the glyph; m_yOffset stays the plain glyph's.
    int32_t margin = GlyphStyle::Margin(style, pixelSize);
    int32_t left = (face->glyph->bitmap_left >= 0 ? face->glyph->bitmap_left : face->glyph->bitmap_left - scale + 1) / scale;
    int32_t inset = face->glyph->bitmap_left - left * scale;
    int32_t width = (inset + large.width + scale - 1) / scale + 2 * margin;
    int32_t height = static_cast<int32_t>(pixelSize);
    int32_t top = (static_cast<int32_t>(baseline) + data->m_yOffset) * scale - face->glyph->bitmap_top;
    Mask cell(width * scale, height * scale);

    for (int32_t y = std::max(0, -top); y < large.rows && top + y < cell.height; y++) {
        memcpy(&cell.texels[static_cast<size_t>(top + y) * cell.width + margin * scale + inset], large.buffer + y * large.pitch, large.width);
    }

    Mask alpha;
    Mask shade;
    GlyphStyle::Apply(style, cell, pixelSize, code, alpha, shade);

    size_t size = alpha.texels.size();
    uint8_t* pixels = static_cast<uint8_t*>(SMemAlloc(2 * size, __FILE__, __LINE__, 0));

    if (!pixels) {
        return;
    }

    for (size_t i = 0; i < size; i++) {
        // An outlined glyph's texels are its colour's brightness, and any but 0 belongs to it.
        pixels[i] = !outlined ? alpha.texels[i] : alpha.texels[i] < 100 ? 0 : std::max<uint8_t>(shade.texels[i], 16);
        pixels[size + i] = shade.texels[i];
    }

    SMemFree(data->m_data, __FILE__, __LINE__, 0);
    data->m_data = pixels;
    data->m_dataSize = static_cast<uint32_t>(2 * size);
    data->m_shades = static_cast<uint32_t>(size);
    data->m_glyphPitch = width;
    data->m_glyphWidth = width;
    data->m_glyphHeight = height;
    data->m_glyphCellWidth = width + padding;
    data->m_glyphBearing = static_cast<float>(left - margin);
    data->m_yStart = 0;
}
