#include "Engine/Source/Retail/RetailEdgeFade.h"
#include "Engine/Source/Retail/RetailModelData.h"

namespace Retail {

namespace {
constexpr size_t BATCH_SHADER = 0x02;
constexpr size_t BATCH_FLAGS2 = 0x06;   // Retail's second flags, in the 3.3.5 geosetIndex.
}

bool ResolveEdgeFades(const std::vector<uint8_t>& skin, const std::vector<uint8_t>& edgf, std::vector<M2EdgeFade::Fade>& fades, std::string& error) {
    Span batches;
    if (!ReadSpan(skin, SkinAt::BATCHES, BATCH_SIZE, "batches", batches, error)) {
        return false;
    }

    fades.clear();
    uint32_t ordinal = 0;
    for (uint32_t i = 0; i < batches.count; i++) {
        size_t batch = batches.At(i, BATCH_SIZE);
        uint16_t flags2 = Get<uint16_t>(skin, batch + BATCH_FLAGS2);
        fades.push_back(M2EdgeFade::FadeOf(Get<uint16_t>(skin, batch + BATCH_SHADER), flags2, ordinal, edgf));
        ordinal += (flags2 & M2EdgeFade::BATCH_HAS_RECORD) != 0;
    }
    return true;
}

std::vector<M2EdgeFade::Entry> ViewFades(const std::vector<uint32_t>& origins, const std::vector<M2EdgeFade::Fade>& fades) {
    std::vector<M2EdgeFade::Entry> entries;
    for (uint32_t batch = 0; batch < origins.size(); batch++) {
        uint32_t origin = origins[batch];
        if (origin < fades.size() && fades[origin].Fades()) {
            entries.push_back({ batch, fades[origin] });
        }
    }
    return entries;
}

}
