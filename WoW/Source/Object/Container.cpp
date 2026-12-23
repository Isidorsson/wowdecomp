#include "Container.h"
#include "WoW/Source/Object/Item.h"
#include "WoW/Source/Object/Object.h"

// VERIFY: b88982c6 auto
// OFFSET: 0x004F5210
uint32_t CGContainer::GetSavedIndexFromDataIndex(uint32_t index, uint32_t unused_count, int32_t unused_local) {
    // The saved fields are the slots in order. The original searches a table of them, too slow for this many slots.
    uint32_t saved = index - CGContainerData::FIELD_ID::CONTAINER_FIELD_SLOT_1;

    return saved < CGContainer::NUM_MIRROR_FIELDS ? saved : CGContainerData::NUM_FIELDS;
}

// VERIFY: f16b2571 auto
// OFFSET: 0x004D4280
uint32_t CGContainer::DescriptorToMirrorOffset(uint32_t offset, uint32_t size, int32_t local, uint32_t base) {
    int32_t total = CGItem::TotalFieldsSaved();

    return (offset & 3) + 4 * (total + CGContainer::GetSavedIndexFromDataIndex((offset - base) >> 2, (size + 3) >> 2, local));
}

// VERIFY: cb8dbba0 auto
// OFFSET: 0x004F5200
int32_t CGContainer::TotalFieldsSaved() {
    return CGItem::TotalFieldsSaved() + CGContainer::NUM_MIRROR_FIELDS;
}
