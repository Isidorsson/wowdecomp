#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>
#include "WoW/Source/Ui/AccountBankPacket.h"
#include "Tools/Tests/Check.h"

// CMSG_ACCOUNT_BANK and SMSG_ACCOUNT_BANK, as the world server writes and reads them (AccountBankPacket.h).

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

static bool Read(const Bytes& data, AccountBankMessage& message) {
    return ReadAccountBankMessage(data.data(), data.size(), message);
}

static void AddRow(Bytes& to, uint8_t slot, uint32_t guid, uint32_t entry, uint32_t count, std::initializer_list<uint8_t> flags, uint32_t durability, std::initializer_list<const char*> texts) {
    Add(to, { slot });
    AddU32(to, guid);
    AddU32(to, entry);
    AddU32(to, count);
    Add(to, flags);
    AddU32(to, durability);
    AddU32(to, durability ? durability + 1 : 0);
    for (const char* text : texts) {
        AddText(to, text);
    }
}

static Bytes TabOfTwo() {
    Bytes data = { 1, 1 };
    AddU32(data, 0x01020304);
    Add(data, { 7, 3 });
    AddText(data, "That slot is taken.");
    Add(data, { 2 });
    AddRow(data, 0, 0xFFFFFFFE, 2589, 20, { 1, 0, 1 }, 0, { "item:2589:0:0:0:0:0:0:0", "Linen Cloth", "INV_Fabric_Linen_01", "" });
    AddRow(data, 97, 7, 25, 1, { 2, 1, 0 }, 19, { "item:25", "Worn Shortsword", "", "Thrall" });
    return data;
}

TEST(AnAccountBankHelloHoldsTheSizeOfTheBank) {
    AccountBankMessage message;

    CHECK(Read({ 1, 0, 1, 8, 98 }, message));
    CHECK(message.type == AccountBankMessage::HELLO && message.enabled);
    CHECK(message.tabs == 8 && message.slotsPerTab == 98);
    CHECK(Read({ 1, 0, 0, 8, 98 }, message));
    CHECK(!message.enabled);
}

TEST(AnAccountBankTabHoldsItsHeaderAndEveryRow) {
    AccountBankMessage message;
    CHECK(Read(TabOfTwo(), message));
    CHECK(message.type == AccountBankMessage::TAB);

    const AccountBankTab& tab = message.tab;
    CHECK(tab.request == 0x01020304 && tab.tab == 7);
    CHECK(tab.status == 3 && tab.message == "That slot is taken.");
    CHECK(tab.rows.size() == 2);
    if (tab.rows.size() != 2) {
        return;
    }

    const AccountBankRow& cloth = tab.rows[0];
    CHECK(cloth.slot == 0 && cloth.guid == 0xFFFFFFFE && cloth.entry == 2589 && cloth.count == 20);
    CHECK(cloth.quality == 1 && cloth.soulbound == 0 && cloth.canTake == 1);
    CHECK(cloth.durability == 0 && cloth.maxDurability == 0);
    CHECK(cloth.link == "item:2589:0:0:0:0:0:0:0" && cloth.name == "Linen Cloth");
    CHECK(cloth.icon == "INV_Fabric_Linen_01" && cloth.boundTo.empty());

    const AccountBankRow& sword = tab.rows[1];
    CHECK(sword.slot == 97 && sword.guid == 7 && sword.entry == 25 && sword.count == 1);
    CHECK(sword.quality == 2 && sword.soulbound == 1 && sword.canTake == 0);
    CHECK(sword.durability == 19 && sword.maxDurability == 20);
    CHECK(sword.link == "item:25" && sword.name == "Worn Shortsword" && sword.icon.empty() && sword.boundTo == "Thrall");
}

TEST(AccountBankCountsHoldEveryItem) {
    Bytes data = { 1, 2, 2, 0 };
    AddU32(data, 2589);
    AddU32(data, 2016 * 20);
    AddU32(data, 0xFFFFFFFE);
    AddU32(data, 1);

    AccountBankMessage message;
    CHECK(Read(data, message));
    CHECK(message.type == AccountBankMessage::COUNTS && message.counts.size() == 2);
    CHECK(message.counts[0].entry == 2589 && message.counts[0].count == 2016 * 20);
    CHECK(message.counts[1].entry == 0xFFFFFFFE && message.counts[1].count == 1);
    CHECK(Read({ 1, 2, 0, 0 }, message) && message.counts.empty());

    data.pop_back();
    CHECK(!Read(data, message));
}

TEST(AnEmptyAccountBankTabHasNoRows) {
    AccountBankMessage message;
    CHECK(Read(TabOfTwo(), message));
    CHECK(Read({ 1, 1, 5, 0, 0, 0, 2, 0, 0, 0 }, message));
    CHECK(message.tab.request == 5 && message.tab.tab == 2 && message.tab.status == 0);
    CHECK(message.tab.message.empty() && message.tab.rows.empty());
}

TEST(AnAccountBankTabHoldsAsManyRowsAsItsNumberCan) {
    Bytes data = { 1, 1, 1, 0, 0, 0, 0, 0, 0, 255 };
    for (uint32_t i = 0; i < 255; i++) {
        AddRow(data, static_cast<uint8_t>(i), i + 1, 2589, 20, { 1, 0, 1 }, 0, { "item:2589", "Linen Cloth", "", "" });
    }

    AccountBankMessage message;
    CHECK(Read(data, message));
    CHECK(message.tab.rows.size() == 255 && message.tab.rows.back().slot == 254 && message.tab.rows.back().guid == 255);
}

// However a message is cut short, it is refused and the last good one stays.
TEST(ACutAccountBankMessageChangesNothing) {
    AccountBankMessage message;
    CHECK(Read(TabOfTwo(), message));

    for (const Bytes& whole : { TabOfTwo(), Bytes{ 1, 0, 1, 8, 98 } }) {
        for (std::size_t size = 0; size < whole.size(); size++) {
            // A buffer of exactly this size, so that a checked build notices a read past it
            Bytes cut(whole.begin(), whole.begin() + size);
            CHECK(!Read(cut, message));
        }
    }

    CHECK(message.type == AccountBankMessage::TAB && message.tab.request == 0x01020304 && message.tab.rows.size() == 2);
}

TEST(AnAccountBankMessageOfAnotherShapeIsRefused) {
    AccountBankMessage message;
    CHECK(!Read({ 2, 0, 1, 8, 98 }, message));
    CHECK(!Read({ 1, 2, 1, 8, 98 }, message));
    CHECK(!Read({ 1, 0, 1, 8, 98, 0 }, message));

    Bytes longer = TabOfTwo();
    longer.push_back(0);
    CHECK(!Read(longer, message));

    // More rows than there are bytes
    CHECK(!Read({ 1, 1, 5, 0, 0, 0, 2, 0, 0, 255, 1, 2, 3 }, message));
}

TEST(AnAccountBankRequestIsWrittenFieldByField) {
    AccountBankRequest request;
    request.action = ACCOUNT_BANK_MOVE;
    request.request = 0x04030201;
    request.view = 5;
    request.tab = 6;
    request.slot = 7;
    request.item = 0x0B0A0908;
    request.count = 0x0F0E0D0C;
    request.bag = 16;
    request.bagSlot = 17;
    request.destTab = 18;
    request.destSlot = 19;

    Bytes expected = { 1, 3, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 };
    CHECK(WriteAccountBankRequest(request) == expected);
}

TEST(AnAccountBankRequestIsZeroWhereItIsNotFilled) {
    Bytes expected(21);
    expected[0] = 1;
    CHECK(WriteAccountBankRequest(AccountBankRequest()) == expected);
}
