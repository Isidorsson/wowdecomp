#include "Engine/Source/Retail/RetailViews.h"
#include "Engine/Source/Retail/RetailModelData.h"
#include <algorithm>

namespace Retail {

bool ChooseViews(const std::vector<uint8_t>& m2, const std::vector<uint32_t>& sfid, const FileReader& read, ViewSkins& chosen, std::string& readError) {
    uint32_t views = sfid.empty() ? 0 : std::min<uint32_t>(Get<uint32_t>(m2, M2At::VIEWS), static_cast<uint32_t>(sfid.size()));
    chosen = {};
    chosen.fileDataIds.assign(sfid.begin(), sfid.begin() + views);
    chosen.originals.resize(views);

    for (uint32_t view = 0; view < views; view++) {
        std::string error;
        if (!read || !read(sfid[view], chosen.originals[view], error)) {
            readError = "skin " + std::to_string(view) + " (" + std::to_string(sfid[view]) + ") not read (" + error + ")";
            return false;
        }
    }
    return true;
}

}
