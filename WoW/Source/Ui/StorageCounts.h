#ifndef WOW_SOURCE_UI_STORAGECOUNTS_H
#define WOW_SOURCE_UI_STORAGECOUNTS_H

#include <cstdint>
#include <unordered_map>
#include <unordered_set>

// Not in the original. How much of every item is in a storage on the server, by item id.
using StorageCounts = std::unordered_map<int32_t, int32_t>;

int32_t GetStorageCount(const StorageCounts& counts, int32_t itemId);

// The items whose count is not the same in both
std::unordered_set<int32_t> CompareStorageCounts(const StorageCounts& before, const StorageCounts& now);

std::unordered_set<int32_t> GetStoredItems(const StorageCounts& counts);

// The action buttons with these items, and the spells and recipes that show how often their reagents suffice
void UpdateItemUses(const std::unordered_set<int32_t>& items);

#endif
