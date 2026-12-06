#ifndef ENGINE_SOURCE_RETAIL_RETAILEDGEFADE_H
#define ENGINE_SOURCE_RETAIL_RETAILEDGEFADE_H

#include <cstdint>
#include <string>
#include <vector>
#include "Engine/Source/Model2/M2EdgeFade.h"

// The edge fade of a retail model's batches (Engine/Source/Model2/M2EdgeFade.h), resolved on each view's original skin.
// SplitSections and ShadeBatches say which original batch each batch they make comes from.

namespace Retail {

// The fade of every batch of an original retail skin, in its batch order, from the model's EDGF chunk.
bool ResolveEdgeFades(const std::vector<uint8_t>& skin, const std::vector<uint8_t>& edgf, std::vector<M2EdgeFade::Fade>& fades, std::string& error);

// The fading batches of a view whose batches come from the original batches origins names.
std::vector<M2EdgeFade::Entry> ViewFades(const std::vector<uint32_t>& origins, const std::vector<M2EdgeFade::Fade>& fades);

}

#endif
