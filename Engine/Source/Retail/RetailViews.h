#ifndef ENGINE_SOURCE_RETAIL_RETAILVIEWS_H
#define ENGINE_SOURCE_RETAIL_RETAILVIEWS_H

#include <cstdint>
#include <string>
#include <vector>
#include "Engine/Source/Retail/RetailBoneWindows.h"
#include "Engine/Source/Retail/RetailModel.h"

// Which retail skins a converted model keeps as its views: the ones SFID lists first, one per view. The client draws
// a skin past 65,535 corners whole (32-bit index pools), so no view gives way to a LOD skin.

namespace Retail {

struct ViewSkins {
    std::vector<uint32_t> fileDataIds;
    std::vector<std::vector<uint8_t>> originals;
    BoneWindowPlan plan;   // The kept views' bone windows, as PlanBoneWindows plans them.
};

// The views' skins, in SFID order. False with readError when one is not read; chosen then keeps the views unread.
bool ChooseViews(const std::vector<uint8_t>& m2, const std::vector<uint32_t>& sfid, const FileReader& read, ViewSkins& chosen, std::string& readError);

}

#endif
