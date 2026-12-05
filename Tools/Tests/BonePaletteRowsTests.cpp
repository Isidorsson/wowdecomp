#include "Engine/Source/Gx/GxBonePaletteRows.h"
#include "Tools/Tests/Check.h"
#include <vector>

// The Vulkan runtime puts a bone palette into the vertex registers from c31 too; the device's copy of the registers
// takes the same rows, so it never holds what the runtime no longer does.

static constexpr float CANARY = -7.0f;

static C34Matrix Bone(float base) {
    C34Matrix bone;
    float* value = &bone.a0;
    for (uint32_t i = 0; i < 12; i++) {
        value[i] = base + static_cast<float>(i);
    }
    return bone;
}

static std::vector<float> Registers() {
    return std::vector<float>(GX_REGISTER_ROWS * 4, CANARY);
}

TEST(bone_palette_rows_hold_each_bone_as_three_rows_from_c31) {
    std::vector<float> registers = Registers();
    const C34Matrix bones[] = { Bone(0.0f), Bone(100.0f) };

    CHECK(GxBonePaletteRows(registers.data(), bones, 2) == 6);

    // Bone 0's rows: (a0 b0 c0 d0), (a1 b1 c1 d1), (a2 b2 c2 d2).
    const float* row = &registers[GX_BONE_PALETTE_FIRST_ROW * 4];
    CHECK(row[0] == 0.0f && row[1] == 3.0f && row[2] == 6.0f && row[3] == 9.0f);
    CHECK(row[4] == 1.0f && row[5] == 4.0f && row[6] == 7.0f && row[7] == 10.0f);
    CHECK(row[8] == 2.0f && row[9] == 5.0f && row[10] == 8.0f && row[11] == 11.0f);
    // Bone 1 follows.
    CHECK(row[12] == 100.0f && row[13] == 103.0f && row[14] == 106.0f && row[15] == 109.0f);
    CHECK(row[20] == 102.0f && row[23] == 111.0f);
}

TEST(bone_palette_rows_leave_the_rows_around_them) {
    std::vector<float> registers = Registers();
    const C34Matrix bone = Bone(1.0f);

    GxBonePaletteRows(registers.data(), &bone, 1);

    for (uint32_t c = 0; c < 4; c++) {
        CHECK(registers[(GX_BONE_PALETTE_FIRST_ROW - 1) * 4 + c] == CANARY);
        CHECK(registers[(GX_BONE_PALETTE_FIRST_ROW + 3) * 4 + c] == CANARY);
    }
}

TEST(bone_palette_rows_stop_at_the_last_register) {
    std::vector<float> registers = Registers();
    registers.resize(registers.size() + 4, CANARY);
    std::vector<C34Matrix> bones(256, Bone(1.0f));

    const uint32_t rows = GxBonePaletteRows(registers.data(), bones.data(), static_cast<uint32_t>(bones.size()));

    CHECK(rows == (GX_REGISTER_ROWS - GX_BONE_PALETTE_FIRST_ROW) / 3 * 3);
    CHECK(GX_BONE_PALETTE_FIRST_ROW + rows <= GX_REGISTER_ROWS);
    for (uint32_t c = 0; c < 4; c++) {
        CHECK(registers[GX_REGISTER_ROWS * 4 + c] == CANARY);
    }
}

TEST(bone_palette_rows_take_no_bones_as_nothing) {
    std::vector<float> registers = Registers();
    const C34Matrix bone = Bone(1.0f);

    CHECK(GxBonePaletteRows(registers.data(), &bone, 0) == 0);
    CHECK(GxBonePaletteRows(registers.data(), nullptr, 4) == 0);
    CHECK(registers[GX_BONE_PALETTE_FIRST_ROW * 4] == CANARY);
}
