#ifndef WOW_SOURCE_UI_DIGITALSTORAGEPACKET_H
#define WOW_SOURCE_UI_DIGITALSTORAGEPACKET_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Not in the original. The bodies of CMSG_DIGITAL_STORAGE and SMSG_DIGITAL_STORAGE: numbers little-endian, strings
// UTF-8 with a NUL at the end. Pure: no engine, no Lua.

enum DIGITAL_STORAGE_ACTION : uint8_t {
    DIGITAL_STORAGE_BROWSE = 0,
    DIGITAL_STORAGE_STORE = 1,
    DIGITAL_STORAGE_STORE_ALL = 2,
    DIGITAL_STORAGE_WITHDRAW = 3,
    DIGITAL_STORAGE_SPLIT = 4,
    DIGITAL_STORAGE_MERGE = 5,
    DIGITAL_STORAGE_EXPAND = 6,
    DIGITAL_STORAGE_FAVORITE = 7,
    // 8 was the tag of an item, which the server refuses now
    DIGITAL_STORAGE_USE = 9,
    DIGITAL_STORAGE_EQUIP = 10,
    DIGITAL_STORAGE_SELL = 11,
    DIGITAL_STORAGE_DESTROY = 12,
    DIGITAL_STORAGE_SET_CRAFT_SOURCE = 13,  // count is a DIGITAL_STORAGE_CRAFT_SOURCE
    DIGITAL_STORAGE_PLACE = 14,  // count is the slot, destBag the group it is in, 0 for none
    DIGITAL_STORAGE_SET_GROUP = 15,  // count is the group, 0 for none
    DIGITAL_STORAGE_SAVE_GROUP = 16,  // count is the group, 0 for a new one; text its name, empty to delete it
    DIGITAL_STORAGE_MOVE_GROUP = 17,  // count is the group, item the group it goes in front of, 0 for the end
    DIGITAL_STORAGE_KEEP_ORDER = 18,  // sort and flags are the order that the slots get
    DIGITAL_STORAGE_SELL_JUNK = 19,  // target is the vendor
    NUM_DIGITAL_STORAGE_ACTIONS,
};

// The others follow in this order
enum DIGITAL_STORAGE_CRAFT_SOURCE : uint8_t {
    DIGITAL_STORAGE_CRAFT_BAGS = 0,
    DIGITAL_STORAGE_CRAFT_STORAGE = 1,
    DIGITAL_STORAGE_CRAFT_ACCOUNT_BANK = 2,
};

constexpr uint8_t NUM_DIGITAL_STORAGE_CATEGORIES = 8;
constexpr uint8_t NUM_DIGITAL_STORAGE_SORTS = 7;
constexpr uint8_t DIGITAL_STORAGE_SORT_UNUSED = 4;  // was by tag; the server does not answer a request with it

// flags
constexpr uint8_t DIGITAL_STORAGE_REVERSE = 1;
constexpr uint8_t DIGITAL_STORAGE_NO_GAPS = 2;  // no empty slots in the list
constexpr uint8_t DIGITAL_STORAGE_NEW_LAST = 4;  // new items go behind the last one

// Longest text and search the server takes, without the NUL
constexpr std::size_t DIGITAL_STORAGE_MAX_TEXT = 80;

// destBag and destSlot when the server may choose the place
constexpr uint8_t DIGITAL_STORAGE_ANYWHERE = 255;

struct DigitalStorageRequest {
    uint8_t action = DIGITAL_STORAGE_BROWSE;
    uint32_t request = 0;
    uint32_t item = 0;  // low GUID; 0 for DIGITAL_STORAGE_USE and _EQUIP takes any stack of the item id in count
    uint32_t count = 0;  // the quoted price for DIGITAL_STORAGE_EXPAND
    uint32_t offset = 0;
    uint8_t pageSize = 0;
    uint8_t category = 0;
    uint8_t sort = 0;
    uint8_t destBag = DIGITAL_STORAGE_ANYWHERE;
    uint8_t destSlot = DIGITAL_STORAGE_ANYWHERE;
    uint64_t target = 0;
    const char* text = "";
    const char* search = "";
    uint8_t flags = 0;
};

struct DigitalStorageRow {
    uint32_t guid;  // 0 for an empty slot, which has nothing else
    uint32_t entry;
    uint32_t count;
    uint8_t quality;
    uint8_t favorite;
    uint8_t category;
    uint8_t inventoryType;
    uint8_t soulbound;
    uint32_t durability;
    uint32_t maxDurability;
    std::string link;
    std::string name;
    std::string icon;
    uint32_t newSerial;  // 0 when it is not new, else higher for what came later
    uint32_t slot;  // from 0, within its group
};

// A part of the filtered list; the parts follow each other in the order of the list
struct DigitalStoragePart {
    uint8_t group;  // 0 for what is in no group
    uint32_t rows;
    uint32_t items;
};

struct DigitalStoragePage {
    uint32_t request;  // 0 when the server sent it unasked
    uint32_t capacity;
    uint32_t used;
    uint32_t total;  // rows after the filters, empty slots included
    uint32_t offset;
    uint32_t upgradePrice;
    uint32_t upgradeSlots;
    uint8_t status;
    std::string message;
    std::vector<DigitalStorageRow> rows;
    uint32_t items;  // after the filters
    std::vector<DigitalStoragePart> parts;
};

struct DigitalStorageGroup {
    uint8_t id;
    std::string name;
};

// How the player arranged the list
struct DigitalStorageArrangement {
    bool hasOwnOrder = false;
    std::vector<DigitalStorageGroup> groups;  // in their order
};

struct DigitalStorageCount {
    uint32_t entry;
    uint32_t count;
    uint32_t totemCategory;
};

struct DigitalStorageMessage {
    enum TYPE : uint8_t {
        HELLO = 0,
        PAGE = 1,
        COUNTS = 2,
        FAVORITES = 3,
        CRAFTING = 4,
        ARRANGEMENT = 5,
        CHANGED = 6,  // the list is not what it was; whoever shows it asks for a page
    };

    // Only the part that belongs to the type is filled
    uint8_t type = HELLO;
    bool enabled = false;
    DigitalStoragePage page = {};
    std::vector<DigitalStorageCount> counts;
    std::vector<uint32_t> favorites;  // item ids
    uint8_t craftSource = DIGITAL_STORAGE_CRAFT_BAGS;
    DigitalStorageArrangement arrangement;
};

// False, and message untouched, unless data is exactly one well-formed message
bool ReadDigitalStorageMessage(const uint8_t* data, std::size_t size, DigitalStorageMessage& message);

std::vector<uint8_t> WriteDigitalStorageRequest(const DigitalStorageRequest& request);

#endif
