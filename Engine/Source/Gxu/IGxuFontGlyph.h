#ifndef ENGINE_SOURCE_GXU_IGXUFONTGLYPH_H
#define ENGINE_SOURCE_GXU_IGXUFONTGLYPH_H

#include <cstddef>
#include <cstdint>
#include <freetype/freetype.h>

#include "Engine/Source/Gxu/GlyphStyle.h"

struct GLYPHBITMAPDATA;

bool IGxuFontGlyphRenderGlyph(FT_Face face, uint32_t pixelSize, uint32_t code, uint32_t baseline, GLYPHBITMAPDATA* dataPtr, int32_t monochrome, uint32_t padding);

// Not in the original: the glyph @p data holds drawn again with square pixels @p block wide, on @p baseline. Its advance
// stays, so text takes the same room. A glyph without marks (a space) is left as it is.
void IGxuFontGlyphPixelate(FT_Face face, uint32_t pixelSize, uint32_t block, uint32_t code, uint32_t baseline, GLYPHBITMAPDATA* data, bool monochrome, uint32_t padding);
// The same, drawn in @p style. An outlined glyph gets no soft edge, as the outline goes around every mark.
void IGxuFontGlyphStyled(FT_Face face, uint32_t pixelSize, GlyphStyle::Style style, uint32_t code, uint32_t baseline, GLYPHBITMAPDATA* data, bool outlined, uint32_t padding);

#endif
