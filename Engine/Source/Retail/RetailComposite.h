#ifndef ENGINE_SOURCE_RETAIL_RETAILCOMPOSITE_H
#define ENGINE_SOURCE_RETAIL_RETAILCOMPOSITE_H

#include <cstdint>
#include <vector>
#include "Engine/Source/Retail/BakeBlp.h"

namespace Retail {

// Retail's character texture composition: layers drawn in order, each resampled into its rect and blended over what
// is there. Blend modes are ChrModelTextureLayer's, named as wow.export's compositor names them
// (src/js/3D/renderers/CharMaterialRenderer.js); the player-race bodies use these six.
constexpr uint32_t BLEND_BLIT = 1;             // The layer as is, alpha included.
constexpr uint32_t BLEND_MULTIPLY = 4;         // Below times layer, then over by that product's alpha.
constexpr uint32_t BLEND_OVERLAY = 6;          // Overlay of the layer on below, then over by the layer's alpha.
constexpr uint32_t BLEND_SCREEN = 7;           // Screen of the layer on below, then over by the layer's alpha.
constexpr uint32_t BLEND_ALPHA_STRAIGHT = 9;   // Over by the layer's alpha, alpha accumulated.
constexpr uint32_t BLEND_ALPHA = 15;           // Over by the layer's alpha, alpha too (any mode not named above).

struct CompositeRect {
    uint32_t x = 0;
    uint32_t y = 0;
    uint32_t width = 0;
    uint32_t height = 0;

    bool operator==(const CompositeRect& other) const { return x == other.x && y == other.y && width == other.width && height == other.height; }
};

struct CompositeLayer {
    const Image* image;
    CompositeRect rect;   // Clipped to the composite.
    uint32_t blend;
};

// A width by height image, transparent black, with every layer drawn in order. A layer resamples its image
// bilinearly into its rect.
Image Compose(uint32_t width, uint32_t height, const std::vector<CompositeLayer>& layers);

// Every texel fully opaque, its colour kept. A composed skin the body draws alpha keyed (texels under about 224 are
// dropped) would otherwise show see-through cracks along every soft layer edge (underwear, scalp, item outlines),
// where blending leaves the alpha below the key.
void MakeOpaque(Image& image);

}

#endif
