#ifndef ENGINE_SOURCE_RETAIL_ITEMCHOICES_H
#define ENGINE_SOURCE_RETAIL_ITEMCHOICES_H

#include <cstdint>
#include <string>
#include "Engine/Source/Retail/BrowserMarshal.h"

// What the Build SQL page asks of each item row instead of the retail item's own values. A number left out (or -1)
// keeps the retail value. The shape (class, subclass, inventory type) is only for a lone item: a set's pieces each
// keep their own slot.
//   Numbers: quality (0-7, above is Heirloom), classId, subclass, inventoryType, bonding (0-4), allowableClass (a class
//   mask; 0 or no 3.3.5 class in it is every class).
//   Texts: stats ("retail", "none"), combat ("retail" armour and damage, "base": the base's, "zero").

namespace Retail {

enum class ItemCombat { Retail, Base, Zero };

struct ItemChoices {
    int32_t quality = -1;
    bool retailStats = true;
    int32_t classId = -1;
    int32_t subclass = -1;
    int32_t inventoryType = -1;
    bool shapeIgnored = false;   // A shape was asked for, but the build is not of a lone item.
    uint32_t bonding = 0;
    int32_t allowableClass = -1;
    ItemCombat combat = ItemCombat::Retail;
};

// False with error for a stats or combat text or a bonding the page does not offer.
bool ItemChoicesOf(const BuildOptions& options, bool lone, ItemChoices& choices, std::string& error);

}

#endif
