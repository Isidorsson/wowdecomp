#ifndef WOW_SOURCE_OBJECT_CONTAINER_H
#define WOW_SOURCE_OBJECT_CONTAINER_H

#include <cstddef>
#include <cstdint>
#include "WoW/Source/Object/WGUID.h"

class CGContainerData;

class CGContainer {
    public:
    // The original has 36. A slot travels as a uint8_t and 255 is INVENTORY_SLOT_INVALID, so this is the most.
    static const int32_t MAX_SLOTS = 254;
    static const int32_t NUM_MIRROR_FIELDS = MAX_SLOTS * 2;

    static uint32_t DescriptorToMirrorOffset(uint32_t offset, uint32_t size, int32_t local, uint32_t base);
    static uint32_t GetSavedIndexFromDataIndex(uint32_t index, uint32_t unused_count, int32_t unused_local);
    static int32_t TotalFieldsSaved();

    /* 0000 */ CGContainerData* m_container;
    /* 0004 */ void* m_containerMirror;
};

class CGContainerData {
    public:
    // DWORD indices relative to this data block, not absolute network-field indices.
    enum FIELD_ID : uint32_t {
        CONTAINER_FIELD_NUM_SLOTS = 0,
        CONTAINER_ALIGN_PAD = 1,
        CONTAINER_FIELD_SLOT_1 = 2,
        CONTAINER_END = CONTAINER_FIELD_SLOT_1 + CGContainer::NUM_MIRROR_FIELDS,
    };

    // Descriptor spans are measured in DWORDs.
    enum FIELD_SIZE : uint32_t {
        CONTAINER_FIELD_SLOT_1_SIZE = CGContainer::NUM_MIRROR_FIELDS,
    };


    static const int32_t NUM_FIELDS = CONTAINER_END;
    /* 0000 */ uint32_t m_containerFieldNumSlots;
    /* 0004 */ uint8_t m_containerAlignPad [4];
    /* 0008 */ WOWGUID m_containerFieldSlot1 [CGContainer::MAX_SLOTS];
};

#endif
