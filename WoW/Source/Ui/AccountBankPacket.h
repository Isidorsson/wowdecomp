#ifndef WOW_SOURCE_UI_ACCOUNTBANKPACKET_H
#define WOW_SOURCE_UI_ACCOUNTBANKPACKET_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Not in the original. The bodies of CMSG_ACCOUNT_BANK and SMSG_ACCOUNT_BANK: numbers little-endian, strings UTF-8
// with a NUL at the end. Tabs and slots count from 0 here. Pure: no engine, no Lua.

enum ACCOUNT_BANK_ACTION : uint8_t {
    ACCOUNT_BANK_OPEN = 0,
    ACCOUNT_BANK_DEPOSIT = 1,
    ACCOUNT_BANK_WITHDRAW = 2,
    ACCOUNT_BANK_MOVE = 3,
    ACCOUNT_BANK_SORT = 4,
    ACCOUNT_BANK_DEPOSIT_MATERIALS = 5,  // all that the player carries or has stored
    NUM_ACCOUNT_BANK_ACTIONS,
};

// destSlot when the server may choose the place, destTab then says nothing. bag and bagSlot too when the item goes to
// no certain slot, or for ACCOUNT_BANK_DEPOSIT comes from none because it is in the digital storage.
constexpr uint8_t ACCOUNT_BANK_ANYWHERE = 255;

// A field that the action does not use stays 0
struct AccountBankRequest {
    uint8_t action = ACCOUNT_BANK_OPEN;
    uint32_t request = 0;
    uint16_t view = 0;  // the tab that the answer shows
    uint16_t tab = 0;
    uint8_t slot = 0;
    uint32_t item = 0;  // low GUID
    uint32_t count = 0;  // 0 for the whole stack
    uint8_t bag = 0;  // as the server counts bags and their slots
    uint8_t bagSlot = 0;
    uint16_t destTab = 0;
    uint8_t destSlot = 0;
};

struct AccountBankRow {
    uint8_t slot;
    uint32_t guid;
    uint32_t entry;
    uint32_t count;
    uint8_t quality;
    uint8_t category; // as in the digital storage
    uint8_t soulbound;
    uint8_t canTake;
    uint32_t durability;
    uint32_t maxDurability;
    std::string link;
    std::string name;
    std::string icon;
    std::string boundTo;  // the character it is bound to
};

struct AccountBankTab {
    uint32_t request;
    uint16_t tab;
    uint16_t tabs;  // how many there are now: the bank grows
    uint32_t stacks;  // in all tabs
    uint8_t status;
    std::string message;
    std::vector<uint16_t> changed;  // tabs that the request changed
    std::vector<AccountBankRow> rows;  // the filled slots
};

struct AccountBankCount {
    uint32_t entry;
    uint32_t count;
};

struct AccountBankMessage {
    enum TYPE : uint8_t {
        HELLO = 0,
        TAB = 1,
        COUNTS = 2,
    };

    // Only the part that belongs to the type is filled
    uint8_t type = HELLO;
    bool enabled = false;
    uint16_t tabs = 0;
    uint8_t slotsPerTab = 0;
    AccountBankTab tab = {};
    std::vector<AccountBankCount> counts;  // what recipes can use
};

// False, and message untouched, unless data is exactly one well-formed message
bool ReadAccountBankMessage(const uint8_t* data, std::size_t size, AccountBankMessage& message);

std::vector<uint8_t> WriteAccountBankRequest(const AccountBankRequest& request);

#endif
