#include "WoW/Source/Ui/StorageCounts.h"
#include "WoW/Source/DB/DBClient/DBClient.h"
#include "WoW/Source/DB/Rec/SpellRec.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/Ui/ActionBarFrame.h"
#include "WoW/Source/Ui/TradeSkillFrame.h"

int32_t GetStorageCount(const StorageCounts& counts, int32_t itemId) {
    auto count = counts.find(itemId);
    return count != counts.end() ? count->second : 0;
}

std::unordered_set<int32_t> CompareStorageCounts(const StorageCounts& before, const StorageCounts& now) {
    std::unordered_set<int32_t> changed;

    for (const auto& [itemId, count] : before) {
        if (GetStorageCount(now, itemId) != count) {
            changed.insert(itemId);
        }
    }

    for (const auto& [itemId, count] : now) {
        if (!before.count(itemId)) {
            changed.insert(itemId);
        }
    }

    return changed;
}

std::unordered_set<int32_t> GetStoredItems(const StorageCounts& counts) {
    std::unordered_set<int32_t> items;

    for (const auto& [itemId, count] : counts) {
        items.insert(itemId);
    }

    return items;
}

// CGActionBar::UpdateItem looks at every button, so it is only asked about the items and reagents that are on one, not
// about every stored item.
static void UpdateActionBar(const std::unordered_set<int32_t>& items) {
    std::unordered_set<int32_t> used;

    for (uint32_t slot = 0; slot < CGActionBar::NUM_ACTION_SLOTS; slot++) {
        int32_t itemId = CGActionBar::GetItem(slot);

        if (items.count(itemId)) {
            used.insert(itemId);
        }

        int32_t petSpell;
        SpellRec spell;

        if (!g_spellDB.GetRecord(CGActionBar::GetSpell(slot, petSpell), &spell)) {
            continue;
        }

        for (int32_t reagent : spell.m_reagent) {
            if (items.count(reagent)) {
                used.insert(reagent);
            }
        }
    }

    for (int32_t itemId : used) {
        CGActionBar::UpdateItem(itemId);
    }

    CGActionBar::UpdateUsable();
}

void UpdateItemUses(const std::unordered_set<int32_t>& items) {
    // Without the player there is nothing to count for; EnterWorld of the storages catches up
    if (items.empty() || !ClntObjMgrGetActivePlayerObj()) {
        return;
    }

    UpdateActionBar(items);
    CGTradeSkillInfo::RefreshList(0);
}
