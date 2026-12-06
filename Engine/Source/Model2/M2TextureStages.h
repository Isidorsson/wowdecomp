// The texture stages a model batch sets, without a device (CM2SceneRender::SetupTextures binds them).
//
// With the programs on, SetTexMtx writes stage k's matrix to vertex constants c(6 + 2k) and c(7 + 2k). The client's
// model vertex programs read two matrices, c6 to c9; c10 and c11 are the sun's colour and ambient, which
// CM2SceneRender::SetupLighting writes just before. A third stage's matrix lands on them (its identity turns the light
// red and the ambient green), and no model pixel program samples a third stage. The client's own files never have a
// batch of more than two textures; a 3.3.5 file a tool made from a newer model can.

#ifndef ENGINE_SOURCE_MODEL2_M2TEXTURESTAGES_H
#define ENGINE_SOURCE_MODEL2_M2TEXTURESTAGES_H

#include <cstdint>

namespace M2TextureStages {

// The texture matrices the client's model vertex programs read, and the stages it clears.
constexpr uint32_t PROGRAM_STAGES = 2;

// The stages SetupTextures fills from a batch of textureCount textures: all of them on the fixed-function path, which
// keeps a matrix a stage; at most PROGRAM_STAGES with the programs on.
constexpr uint32_t Bound(uint32_t textureCount, bool programs) {
    return programs && textureCount > PROGRAM_STAGES ? PROGRAM_STAGES : textureCount;
}

}

#endif
