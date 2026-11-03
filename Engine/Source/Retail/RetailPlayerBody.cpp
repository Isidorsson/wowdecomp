#include "Engine/Source/Retail/RetailPlayerBody.h"
#include "Engine/Source/Retail/RetailPlayerLook.h"

namespace Retail {

bool PlayerBodyIsRetail(PlayerBodies mode, uint32_t race, uint32_t sex) {
    return mode == PlayerBodies::Retail && ClassicChrModel(race, sex) != 0;
}

DisplayRow PlayerBodyDisplay(const DisplayRow& stock, int32_t bodyModelId) {
    DisplayRow served = stock;
    served.modelId = bodyModelId;
    return served;
}

}
