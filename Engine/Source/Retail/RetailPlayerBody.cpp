#include "Engine/Source/Retail/RetailPlayerBody.h"
#include "Engine/Source/Retail/RetailPlayerLook.h"

namespace Retail {

constexpr size_t STORAGE_TRIES = 3;

bool PlayerBodyIsRetail(PlayerBodies mode, uint32_t race, uint32_t sex) {
    return mode == PlayerBodies::Retail && ClassicChrModel(race, sex) != 0;
}

DisplayRow PlayerBodyDisplay(const DisplayRow& stock, int32_t bodyModelId) {
    DisplayRow served = stock;
    served.modelId = bodyModelId;
    return served;
}

bool FilesCanBeHad(const std::vector<uint32_t>& files, const FileAccess& access, std::string& error) {
    size_t tries = 0;
    for (uint32_t file : files) {
        if (access.held(file)) {
            continue;
        }
        if (access.read(file, error)) {
            return true;
        }
        if (++tries == STORAGE_TRIES) {
            break;
        }
    }
    return tries == 0;
}

}
