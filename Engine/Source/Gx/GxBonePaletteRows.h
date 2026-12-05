// Not in the original: the vertex registers a bone palette fills on the Vulkan device. The runtime copies the palette
// into its registers from c31, as many bones as fit, because rigid programs (sections of no bone influences) read
// their one bone there and not through the palette. The device's copy of the registers (CGxDevice::s_shadowConstants)
// must hold the same rows: otherwise a later draw that sets c31 to what the copy still holds, as particles' identity
// world-view does each frame, counts as no change, is never sent, and draws through a bone.

#ifndef ENGINE_SOURCE_GX_GXBONEPALETTEROWS_H
#define ENGINE_SOURCE_GX_GXBONEPALETTEROWS_H

#include "Engine/Source/Tempest/C34Matrix.h"
#include <cstdint>

constexpr uint32_t GX_REGISTER_ROWS = 256;
constexpr uint32_t GX_BONE_PALETTE_FIRST_ROW = 31;

// Writes the bones into @p registers (GX_REGISTER_ROWS rows of 4 floats) from GX_BONE_PALETTE_FIRST_ROW, three rows a
// bone, (a0 b0 c0 d0) (a1 b1 c1 d1) (a2 b2 c2 d2), as many as fit; returns the rows written.
uint32_t GxBonePaletteRows(float* registers, const C34Matrix* bones, uint32_t count);

#endif
