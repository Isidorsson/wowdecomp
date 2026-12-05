#include "Engine/Source/Gx/GxBonePaletteRows.h"

#include <algorithm>

uint32_t GxBonePaletteRows(float* registers, const C34Matrix* bones, uint32_t count) {
    if (!registers || !bones) {
        return 0;
    }

    constexpr uint32_t ROWS_PER_BONE = 3;
    const uint32_t fit = std::min(count, (GX_REGISTER_ROWS - GX_BONE_PALETTE_FIRST_ROW) / ROWS_PER_BONE);
    float* out = registers + GX_BONE_PALETTE_FIRST_ROW * 4;

    for (uint32_t b = 0; b < fit; b++) {
        const float* m = &bones[b].a0;  // a0 a1 a2 b0 b1 b2 c0 c1 c2 d0 d1 d2

        for (uint32_t row = 0; row < ROWS_PER_BONE; row++) {
            *out++ = m[0 + row];
            *out++ = m[3 + row];
            *out++ = m[6 + row];
            *out++ = m[9 + row];
        }
    }

    return fit * ROWS_PER_BONE;
}
