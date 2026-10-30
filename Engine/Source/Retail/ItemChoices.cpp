#include "Engine/Source/Retail/ItemChoices.h"

namespace Retail {

namespace {

constexpr int32_t MAX_QUALITY = 7;            // Heirloom.
constexpr uint32_t MAX_BONDING = 4;           // Quest item.
constexpr int32_t CLASSIC_CLASSES = 0x5FF;    // Warrior to Death Knight (bits 0-8) and Druid (bit 10).

int32_t Number(const BuildOptions& options, const char* key) {
    auto found = options.numbers.find(key);
    return found != options.numbers.end() && found->second >= 0 ? static_cast<int32_t>(found->second) : -1;
}

std::string Text(const BuildOptions& options, const char* key, const char* fallback) {
    auto found = options.texts.find(key);
    return found != options.texts.end() && !found->second.empty() ? found->second : fallback;
}

bool CombatOf(const std::string& text, ItemCombat& combat) {
    if (text == "retail") {
        combat = ItemCombat::Retail;
    } else if (text == "base") {
        combat = ItemCombat::Base;
    } else if (text == "zero") {
        combat = ItemCombat::Zero;
    } else {
        return false;
    }
    return true;
}

}

bool ItemChoicesOf(const BuildOptions& options, bool lone, ItemChoices& choices, std::string& error) {
    choices = {};
    int32_t quality = Number(options, "quality");
    choices.quality = quality > MAX_QUALITY ? MAX_QUALITY : quality;
    std::string stats = Text(options, "stats", "retail");
    std::string combat = Text(options, "combat", "retail");
    if (stats != "retail" && stats != "none") {
        error = "unknown stats choice '" + stats + "' (retail or none)";
        return false;
    }
    choices.retailStats = stats == "retail";
    if (!CombatOf(combat, choices.combat)) {
        error = "unknown combat choice '" + combat + "' (retail, base or zero)";
        return false;
    }
    int32_t bonding = Number(options, "bonding");
    if (bonding > static_cast<int32_t>(MAX_BONDING)) {
        error = "bonding " + std::to_string(bonding) + " is not a 3.3.5 binding (0 to 4)";
        return false;
    }
    choices.bonding = bonding > 0 ? static_cast<uint32_t>(bonding) : 0;
    int32_t classes = Number(options, "allowableClass");
    choices.allowableClass = classes > 0 && (classes & CLASSIC_CLASSES) ? classes & CLASSIC_CLASSES : -1;
    int32_t shape[] = { Number(options, "classId"), Number(options, "subclass"), Number(options, "inventoryType") };
    bool shaped = shape[0] >= 0 || shape[1] >= 0 || shape[2] >= 0;
    if (lone) {
        choices.classId = shape[0];
        choices.subclass = shape[1];
        choices.inventoryType = shape[2];
    }
    choices.shapeIgnored = shaped && !lone;
    return true;
}

}
