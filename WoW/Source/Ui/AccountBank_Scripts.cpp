#include "WoW/Source/Ui/AccountBank.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "WoW/Source/Ui/AccountBankPacket.h"
#include "WoW/Source/Ui/StorageScriptValues.h"

// Not in the original. The Lua side of CGAccountBank, where tabs and slots count from 1. A Lua error jumps out of the
// function, so everything that can raise one comes before the first object with a destructor.

static const char FUNCTION[] = "AccountBank_Request";

// Not checked against the number of tabs: that changes while a request is on its way, and the server looks anyway
static uint16_t GetTabArgument(lua_State* L, int32_t index, const char* name) {
    return static_cast<uint16_t>(GetWholeArgument(L, FUNCTION, index, name, 1, UINT16_MAX) - 1);
}

static uint8_t GetSlotArgument(lua_State* L, int32_t index, const char* name) {
    return static_cast<uint8_t>(GetWholeArgument(L, FUNCTION, index, name, 1, CGAccountBank::GetSlotsPerTab()) - 1);
}

static int32_t Script_AccountBank_IsAvailable(lua_State* L) {
    if (CGAccountBank::IsAvailable()) {
        lua_pushboolean(L, 1);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_AccountBank_GetInfo(lua_State* L) {
    if (!CGAccountBank::IsAvailable()) {
        lua_pushnil(L);
        return 1;
    }

    lua_pushnumber(L, CGAccountBank::GetNumTabs());
    lua_pushnumber(L, CGAccountBank::GetSlotsPerTab());
    return 2;
}

// Reads the arguments that the action uses and leaves the rest at 0
static int32_t Script_AccountBank_Request(lua_State* L) {
    if (!lua_isnumber(L, 1) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: AccountBank_Request(action, view [, tab, slot, item, count, bag, bagSlot, destTab, destSlot])");
        return 0;
    }

    // Without a bank there are no tabs and slots to check the arguments against
    if (!CGAccountBank::IsAvailable()) {
        lua_pushnil(L);
        return 1;
    }

    AccountBankRequest request;
    request.action = static_cast<uint8_t>(GetWholeArgument(L, FUNCTION, 1, "action", 0, NUM_ACCOUNT_BANK_ACTIONS - 1));
    request.view = GetTabArgument(L, 2, "view");
    bool fromBank = request.action == ACCOUNT_BANK_WITHDRAW || request.action == ACCOUNT_BANK_MOVE;
    bool toBank = request.action == ACCOUNT_BANK_DEPOSIT || request.action == ACCOUNT_BANK_MOVE;

    if (fromBank) {
        request.tab = GetTabArgument(L, 3, "tab");
        request.slot = GetSlotArgument(L, 4, "slot");
    }

    if (fromBank || toBank) {
        request.item = GetWholeArgument(L, FUNCTION, 5, "item", 1, UINT32_MAX);
        request.count = GetWholeArgument(L, FUNCTION, 6, "count", 0, UINT32_MAX, 0);
    }

    if (request.action == ACCOUNT_BANK_DEPOSIT || request.action == ACCOUNT_BANK_WITHDRAW) {
        bool given = GetBagSlotArguments(L, FUNCTION, 7, "bag", 8, "bagSlot", request.bag, request.bagSlot);

        if (!given) {
            request.bag = ACCOUNT_BANK_ANYWHERE;
            request.bagSlot = ACCOUNT_BANK_ANYWHERE;
        }
    }

    if (toBank) {
        request.destSlot = ACCOUNT_BANK_ANYWHERE;

        if (!lua_isnoneornil(L, 10)) {
            request.destTab = GetTabArgument(L, 9, "destTab");
            request.destSlot = GetSlotArgument(L, 10, "destSlot");
        }
    }

    lua_pushnumber(L, CGAccountBank::Send(request));
    return 1;
}

static int32_t Script_AccountBank_GetTab(lua_State* L) {
    const AccountBankTab* tab = CGAccountBank::GetTab();

    if (!tab) {
        lua_pushnil(L);
        return 1;
    }

    lua_checkstack(L, 4);
    lua_createtable(L, 0, 8);
    SetNumberField(L, "request", tab->request);
    SetNumberField(L, "tab", tab->tab + 1);
    SetNumberField(L, "tabs", tab->tabs);
    SetNumberField(L, "stacks", tab->stacks);
    SetNumberField(L, "status", tab->status);
    SetStringField(L, "message", tab->message);
    lua_createtable(L, static_cast<int32_t>(tab->changed.size()), 0);

    for (uint32_t i = 0; i < tab->changed.size(); i++) {
        lua_pushnumber(L, tab->changed[i] + 1);
        lua_rawseti(L, -2, i + 1);
    }

    lua_setfield(L, -2, "changed");
    lua_createtable(L, static_cast<int32_t>(tab->rows.size()), 0);

    for (uint32_t i = 0; i < tab->rows.size(); i++) {
        const AccountBankRow& row = tab->rows[i];
        lua_createtable(L, 0, 13);
        SetNumberField(L, "slot", row.slot + 1);
        SetNumberField(L, "guid", row.guid);
        SetNumberField(L, "entry", row.entry);
        SetNumberField(L, "count", row.count);
        SetNumberField(L, "quality", row.quality);
        SetNumberField(L, "category", row.category);
        SetBooleanField(L, "soulbound", row.soulbound != 0);
        SetBooleanField(L, "canTake", row.canTake != 0);
        SetNumberField(L, "durability", row.durability);
        SetNumberField(L, "maxDurability", row.maxDurability);
        SetStringField(L, "link", row.link);
        SetStringField(L, "name", row.name);
        SetStringField(L, "icon", row.icon);
        SetStringField(L, "boundTo", row.boundTo);
        lua_rawseti(L, -2, i + 1);
    }

    lua_setfield(L, -2, "rows");
    return 1;
}

static int32_t Script_AccountBank_GetCount(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: AccountBank_GetCount(itemId)");
        return 0;
    }

    lua_pushnumber(L, CGAccountBank::GetCount(static_cast<int32_t>(lua_tonumber(L, 1))));
    return 1;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "AccountBank_IsAvailable", &Script_AccountBank_IsAvailable },
    { "AccountBank_GetInfo", &Script_AccountBank_GetInfo },
    { "AccountBank_Request", &Script_AccountBank_Request },
    { "AccountBank_GetTab", &Script_AccountBank_GetTab },
    { "AccountBank_GetCount", &Script_AccountBank_GetCount },
};

void AccountBankRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].m_name, s_ScriptFunctions[i].m_method);
    }
}

void AccountBankUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].m_name);
    }
}
