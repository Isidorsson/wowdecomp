#ifndef WOW_SOURCE_DB_RETAILITEMRECORDS_H
#define WOW_SOURCE_DB_RETAILITEMRECORDS_H

#include <cstddef>
#include <cstdint>

struct ItemDisplayInfoRec;

// Not in the original. One line in Logs/RetailAssets.log, once per model and mesh: an item names a geoset mesh the
// model lacks (a retail boots value on an installed body), so the group's default is drawn (ItemGeosets.h).
void LogItemGeosetFallback(const char* model, uint32_t requested, uint32_t drawn);

// Not in the original. The feet mesh (geoset group 20, past 3.3.5's groups) a retail body draws under boots of a
// display, as retail picks it: the foot without toes (2002) unless the display's second geoset group names one (1 for
// the bare foot of a sandal), and none (0) for -1 (greaves that cover the foot). Boots retail lacks (a stock display)
// take the foot without toes too, as retail draws under boots that name no foot.
uint32_t RetailFeetGeoset(int32_t bootsDisplayId);

// Not in the original. Retail's row of an item display as the client would be served it, even where a stock row wins:
// a retail body wears retail's helm, whose race file fits the retail head. 0 when retail has no such display.
int32_t RetailItemDisplayRecord(int32_t id, ItemDisplayInfoRec* rec);

// Not in the original. Moves a helm path the client composed ("Item\ObjectComponents\Head\<name>") into the folder
// whose helms hang unmoved on a retail head (Retail::RETAIL_HEAD_HELM_FOLDER); false, and path unchanged, otherwise.
bool RetailHeadHelmPath(char* path, size_t size);

#endif
