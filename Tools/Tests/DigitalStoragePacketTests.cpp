#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>
#include "WoW/Source/Ui/DigitalStoragePacket.h"
#include "Tools/Tests/Check.h"

// CMSG_DIGITAL_STORAGE and SMSG_DIGITAL_STORAGE, as the world server writes and reads them (DigitalStoragePacket.h).

using Bytes = std::vector<uint8_t>;

static void Add(Bytes& to, std::initializer_list<uint8_t> bytes) {
    to.insert(to.end(), bytes);
}

static void AddU32(Bytes& to, uint32_t value) {
    Add(to, { static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 24) });
}

static void AddText(Bytes& to, const std::string& text) {
    to.insert(to.end(), text.begin(), text.end());
    to.push_back(0);
}

static bool Read(const Bytes& data, DigitalStorageMessage& message) {
    return ReadDigitalStorageMessage(data.data(), data.size(), message);
}

static Bytes PageWithAnEmptySlot() {
    Bytes data = { 3, 1 };
    AddU32(data, 0x01020304);
    for (uint32_t value : { 256u, 2u, 70002u, 0u, 1000000u, 256u }) {
        AddU32(data, value);
    }
    Add(data, { 3 });
    AddText(data, "Not now.");
    Add(data, { 3 });

    AddU32(data, 0xFFFFFFFE);
    AddU32(data, 2589);
    AddU32(data, 1000);
    Add(data, { 1, 1, 3, 0, 0 });
    AddU32(data, 0);
    AddU32(data, 0);
    for (const char* text : { "item:2589:0:0:0:0:0:0:0", "Linen Cloth", "INV_Fabric_Linen_01" }) {
        AddText(data, text);
    }
    AddU32(data, 0x0A0B0C0D);
    AddU32(data, 69999);

    // The empty slot
    AddU32(data, 0);

    AddU32(data, 7);
    AddU32(data, 25);
    AddU32(data, 1);
    Add(data, { 2, 0, 1, 13, 1 });
    AddU32(data, 19);
    AddU32(data, 20);
    for (const char* text : { "item:25", "Worn Shortsword", "" }) {
        AddText(data, text);
    }
    AddU32(data, 0);
    AddU32(data, 1);

    AddU32(data, 41);
    Add(data, { 2, 7 });
    AddU32(data, 70000);
    AddU32(data, 40);
    Add(data, { 0 });
    AddU32(data, 2);
    AddU32(data, 1);
    return data;
}

static Bytes PageOfEmptySlots(uint8_t rows) {
    Bytes data = { 3, 1 };
    for (uint32_t value : { 1u, 256u, 0u, static_cast<uint32_t>(rows), 0u, 0u, 0u }) {
        AddU32(data, value);
    }
    Add(data, { 0 });
    AddText(data, "");
    Add(data, { rows });
    for (uint32_t i = 0; i < rows; i++) {
        AddU32(data, 0);
    }

    AddU32(data, 0);
    Add(data, { 1, 0 });
    AddU32(data, rows);
    AddU32(data, 0);
    return data;
}

static Bytes Arrangement() {
    Bytes data = { 3, 5, 1, 2, 255 };
    AddText(data, "Raid");
    Add(data, { 1 });
    AddText(data, "Kr\xC3\xA4uter");
    return data;
}

TEST(AStorageHelloSaysWhetherThereIsAStorage) {
    DigitalStorageMessage message;

    CHECK(Read({ 3, 0, 1 }, message));
    CHECK(message.type == DigitalStorageMessage::HELLO && message.enabled);
    CHECK(Read({ 3, 0, 0 }, message));
    CHECK(!message.enabled);
}

TEST(StorageFavoritesAreAListOfItems) {
    DigitalStorageMessage message;
    Bytes data = { 3, 3, 2, 0 };
    AddU32(data, 2589);
    AddU32(data, 25);
    CHECK(Read(data, message));
    CHECK(message.type == DigitalStorageMessage::FAVORITES);
    CHECK((message.favorites == std::vector<uint32_t>{ 2589, 25 }));
    data.pop_back();
    CHECK(!Read(data, message));
}

TEST(AStorageSaysWhereCraftingTakesFrom) {
    DigitalStorageMessage message;

    CHECK(Read({ 3, 4, 2 }, message));
    CHECK(message.type == DigitalStorageMessage::CRAFTING && message.craftSource == DIGITAL_STORAGE_CRAFT_ACCOUNT_BANK);
    CHECK(!Read({ 3, 4 }, message));
    CHECK(!Read({ 3, 4, 1, 0 }, message));
}

TEST(AStoragePageHoldsItsHeaderAndEveryRow) {
    DigitalStorageMessage message;
    CHECK(Read(PageWithAnEmptySlot(), message));
    CHECK(message.type == DigitalStorageMessage::PAGE);

    const DigitalStoragePage& page = message.page;
    CHECK(page.request == 0x01020304);
    CHECK(page.capacity == 256 && page.used == 2 && page.total == 70002 && page.items == 41 && page.offset == 0);
    CHECK(page.upgradePrice == 1000000 && page.upgradeSlots == 256);
    CHECK(page.status == 3 && page.message == "Not now.");
    CHECK(page.rows.size() == 3);
    if (page.rows.size() != 3) {
        return;
    }

    const DigitalStorageRow& cloth = page.rows[0];
    CHECK(cloth.guid == 0xFFFFFFFE && cloth.entry == 2589 && cloth.count == 1000);
    CHECK(cloth.quality == 1 && cloth.favorite == 1 && cloth.category == 3 && cloth.inventoryType == 0 && cloth.soulbound == 0);
    CHECK(cloth.link == "item:2589:0:0:0:0:0:0:0" && cloth.name == "Linen Cloth");
    CHECK(cloth.icon == "INV_Fabric_Linen_01" && cloth.newSerial == 0x0A0B0C0D && cloth.slot == 69999);

    const DigitalStorageRow& empty = page.rows[1];
    CHECK(empty.guid == 0 && empty.entry == 0 && empty.count == 0 && empty.slot == 0);
    CHECK(empty.link.empty() && empty.name.empty() && empty.icon.empty());

    const DigitalStorageRow& sword = page.rows[2];
    CHECK(sword.guid == 7 && sword.inventoryType == 13 && sword.soulbound == 1);
    CHECK(sword.durability == 19 && sword.maxDurability == 20);
    CHECK(sword.name == "Worn Shortsword" && sword.icon.empty() && sword.newSerial == 0 && sword.slot == 1);

    CHECK(page.parts.size() == 2);
    if (page.parts.size() != 2) {
        return;
    }
    CHECK(page.parts[0].group == 7 && page.parts[0].rows == 70000 && page.parts[0].items == 40);
    CHECK(page.parts[1].group == 0 && page.parts[1].rows == 2 && page.parts[1].items == 1);
}

TEST(AStoragePageMayHoldOnlyEmptySlots) {
    DigitalStorageMessage message;
    CHECK(Read(PageOfEmptySlots(255), message));
    CHECK(message.page.rows.size() == 255 && message.page.total == 255 && message.page.items == 0);

    for (const DigitalStorageRow& row : message.page.rows) {
        CHECK(row.guid == 0);
    }

    CHECK(message.page.parts.size() == 1);

    CHECK(Read(PageOfEmptySlots(0), message));
    CHECK(message.page.rows.empty());
}

TEST(AStoragePageWithAnotherNumberOfRowsIsRefused) {
    DigitalStorageMessage message;
    CHECK(Read({ 3, 0, 1 }, message));

    // The number of rows is after the header: version, type, 7 numbers, status and the empty text
    const std::size_t rows = 2 + 7 * 4 + 1 + 1;
    Bytes data = PageOfEmptySlots(3);
    CHECK(data[rows] == 3);

    for (uint8_t wrong : { 0, 2, 4, 255 }) {
        data[rows] = wrong;
        CHECK(!Read(data, message));
    }

    // One byte too many
    data = PageOfEmptySlots(3);
    data.push_back(0);
    CHECK(!Read(data, message));

    // A row that says it is an item, but has nothing more than an empty slot
    data = PageOfEmptySlots(3);
    data[rows + 1] = 7;
    CHECK(!Read(data, message));

    CHECK(message.type == DigitalStorageMessage::HELLO && message.enabled);
}

TEST(AStorageArrangementHoldsTheGroupsInTheirOrder) {
    DigitalStorageMessage message;
    CHECK(Read(Arrangement(), message));
    CHECK(message.type == DigitalStorageMessage::ARRANGEMENT && message.arrangement.hasOwnOrder);
    CHECK(message.arrangement.groups.size() == 2);
    if (message.arrangement.groups.size() != 2) {
        return;
    }
    CHECK(message.arrangement.groups[0].id == 255 && message.arrangement.groups[0].name == "Raid");
    CHECK(message.arrangement.groups[1].id == 1 && message.arrangement.groups[1].name == "Kr\xC3\xA4uter");

    CHECK(Read({ 3, 5, 0, 0 }, message));
    CHECK(!message.arrangement.hasOwnOrder && message.arrangement.groups.empty());
}

TEST(AStorageSaysThatItChangedWithoutAnythingMore) {
    DigitalStorageMessage message;
    CHECK(Read({ 3, 6 }, message));
    CHECK(message.type == DigitalStorageMessage::CHANGED);
    CHECK(!Read({ 3, 6, 0 }, message));
}

TEST(StorageCountsHoldEveryEntry) {
    Bytes data = { 3, 2, 2, 0 };
    for (uint32_t value : { 2589u, 70000u, 0u, 5956u, 1u, 162u }) {
        AddU32(data, value);
    }

    DigitalStorageMessage message;
    CHECK(Read(data, message));
    CHECK(message.type == DigitalStorageMessage::COUNTS && message.counts.size() == 2);
    if (message.counts.size() != 2) {
        return;
    }
    CHECK(message.counts[0].entry == 2589 && message.counts[0].count == 70000 && message.counts[0].totemCategory == 0);
    CHECK(message.counts[1].entry == 5956 && message.counts[1].count == 1 && message.counts[1].totemCategory == 162);
}

// However a message is cut short, it is refused and the last good one stays.
TEST(ACutStorageMessageChangesNothing) {
    Bytes counts = { 3, 2, 1, 0 };
    for (uint32_t value : { 1u, 2u, 3u }) {
        AddU32(counts, value);
    }

    DigitalStorageMessage message;
    CHECK(Read({ 3, 0, 1 }, message));

    for (const Bytes& whole : { PageWithAnEmptySlot(), PageOfEmptySlots(3), counts, Arrangement(), Bytes{ 3, 0, 0 }, Bytes{ 3, 6 } }) {
        for (std::size_t size = 0; size < whole.size(); size++) {
            // A buffer of exactly this size, so that a checked build notices a read past it
            Bytes cut(whole.begin(), whole.begin() + size);
            CHECK(!Read(cut, message));
        }
    }

    CHECK(message.type == DigitalStorageMessage::HELLO && message.enabled);
    CHECK(message.page.rows.empty() && message.counts.empty());
}

TEST(AStorageMessageOfAnotherShapeIsRefused) {
    DigitalStorageMessage message;
    CHECK(!Read({ 2, 0, 1 }, message));
    CHECK(!Read({ 3, 7 }, message));
    CHECK(!Read({ 3, 3, 1 }, message));
    CHECK(!Read({ 3, 0, 1, 0 }, message));

    // More rows and more counts than there are bytes
    CHECK(!Read({ 3, 2, 0xFF, 0xFF, 1, 0, 0, 0 }, message));

    // More groups than there are bytes
    CHECK(!Read({ 3, 5, 0, 2, 1, 'a', 0 }, message));
}

TEST(AStorageRequestIsWrittenFieldByField) {
    DigitalStorageRequest request;
    request.action = DIGITAL_STORAGE_WITHDRAW;
    request.request = 0x04030201;
    request.item = 0x08070605;
    request.count = 20;
    request.offset = 100;
    request.pageSize = 50;
    request.category = 5;
    request.sort = 2;
    request.destBag = 19;
    request.destSlot = 253;
    request.target = 0xF130000000000102;
    request.text = "ab";
    request.search = "c";
    request.flags = DIGITAL_STORAGE_REVERSE | DIGITAL_STORAGE_NO_GAPS | DIGITAL_STORAGE_NEW_LAST;

    Bytes expected = { 3, 3, 1, 2, 3, 4, 5, 6, 7, 8, 20, 0, 0, 0, 100, 0, 0, 0, 50, 5, 2, 19, 253, 2, 1, 0, 0, 0, 0, 0x30, 0xF1, 'a', 'b', 0, 'c', 0, 7 };
    CHECK(WriteDigitalStorageRequest(request) == expected);
}

TEST(AStorageRequestLeavesThePlaceToTheServerUnlessToldOtherwise) {
    DigitalStorageRequest request;
    Bytes data = WriteDigitalStorageRequest(request);

    CHECK(data.size() == 34);
    CHECK(data[21] == 255 && data[22] == 255);
    CHECK(data[33] == 0);
}
