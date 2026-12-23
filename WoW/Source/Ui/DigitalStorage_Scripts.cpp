#include "WoW/Source/Ui/DigitalStorage.h"
#include <cstring>
#include "Engine/Source/FrameScript/FrameScript.h"
#include "WoW/Source/Object/ObjectClient/Bag_C.h"
#include "WoW/Source/Object/ObjectClient/UnitCombatLog_C.h"
#include "WoW/Source/Ui/ContainerFrame.h"
#include "WoW/Source/Ui/DigitalStoragePacket.h"
#include "WoW/Source/Ui/StorageScriptValues.h"

// Not in the original. The Lua side of CGDigitalStorage. A Lua error jumps out of the function, so everything that can
// raise one comes before the first object with a destructor.

static const char FUNCTION[] = "DigitalStorage_Request";

static const char* GetText(lua_State* L, int32_t index, const char* name) {
    if (lua_isnoneornil(L, index)) {
        return "";
    }

    const char* text = lua_isstring(L, index) ? lua_tolstring(L, index, nullptr) : nullptr;

    if (!text || strlen(text) > DIGITAL_STORAGE_MAX_TEXT) {
        luaL_error(L, "DigitalStorage_Request: %s must be text of at most %d bytes", name, static_cast<int32_t>(DIGITAL_STORAGE_MAX_TEXT));
    }

    return text;
}

static uint64_t GetTarget(lua_State* L, int32_t index) {
    if (lua_isnoneornil(L, index)) {
        return 0;
    }

    const char* text = lua_isstring(L, index) ? lua_tolstring(L, index, nullptr) : "";
    std::size_t digits = !strncmp(text, "0x", 2) ? strspn(text + 2, "0123456789ABCDEFabcdef") : 0;

    if (!digits || digits > 16 || text[2 + digits]) {
        luaL_error(L, "DigitalStorage_Request: target must be a GUID as UnitGUID gives it");
    }

    return StringToGuid(text).m_guid;
}

static int32_t Script_DigitalStorage_IsAvailable(lua_State* L) {
    if (CGDigitalStorage::IsAvailable()) {
        lua_pushboolean(L, 1);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_DigitalStorage_Request(lua_State* L) {
    if (!lua_isnumber(L, 1) || !lua_isnumber(L, 5)) {
        luaL_error(L, "Usage: DigitalStorage_Request(action, itemGuid, count, offset, pageSize [, category, sort, text, search, destBag, destSlot, target, itemId])");
        return 0;
    }

    DigitalStorageRequest request;
    request.action = static_cast<uint8_t>(GetWholeArgument(L, FUNCTION, 1, "action", 0, NUM_DIGITAL_STORAGE_ACTIONS - 1, 0));
    request.item = GetWholeArgument(L, FUNCTION, 2, "itemGuid", 0, UINT32_MAX, 0);
    request.count = GetWholeArgument(L, FUNCTION, 3, "count", 0, UINT32_MAX, 0);
    request.offset = GetWholeArgument(L, FUNCTION, 4, "offset", 0, UINT32_MAX, 0);
    request.pageSize = static_cast<uint8_t>(GetWholeArgument(L, FUNCTION, 5, "pageSize", 1, UINT8_MAX, 0));
    request.category = static_cast<uint8_t>(GetWholeArgument(L, FUNCTION, 6, "category", 0, NUM_DIGITAL_STORAGE_CATEGORIES - 1, 0));
    request.sort = static_cast<uint8_t>(GetWholeArgument(L, FUNCTION, 7, "sort", 0, NUM_DIGITAL_STORAGE_SORTS - 1, 0));
    request.text = GetText(L, 8, "text");
    request.search = GetText(L, 9, "search");
    GetBagSlotArguments(L, FUNCTION, 10, "destBag", 11, "destSlot", request.destBag, request.destSlot);
    request.target = GetTarget(L, 12);

    if (CGDigitalStorage::IsAvailable()) {
        lua_pushnumber(L, CGDigitalStorage::Send(request, static_cast<int32_t>(GetWholeArgument(L, FUNCTION, 13, "itemId", 0, INT32_MAX, 0))));
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_DigitalStorage_GetPage(lua_State* L) {
    const DigitalStoragePage* page = CGDigitalStorage::GetPage();

    if (!page) {
        lua_pushnil(L);
        return 1;
    }

    lua_checkstack(L, 4);
    lua_createtable(L, 0, 10);
    SetNumberField(L, "request", page->request);
    SetNumberField(L, "capacity", page->capacity);
    SetNumberField(L, "used", page->used);
    SetNumberField(L, "total", page->total);
    SetNumberField(L, "offset", page->offset);
    SetNumberField(L, "upgradePrice", page->upgradePrice);
    SetNumberField(L, "upgradeSlots", page->upgradeSlots);
    SetNumberField(L, "status", page->status);
    SetStringField(L, "message", page->message);
    lua_createtable(L, static_cast<int32_t>(page->rows.size()), 0);

    for (uint32_t i = 0; i < page->rows.size(); i++) {
        const DigitalStorageRow& row = page->rows[i];
        lua_createtable(L, 0, 14);
        SetNumberField(L, "guid", row.guid);
        SetNumberField(L, "entry", row.entry);
        SetNumberField(L, "count", row.count);
        SetNumberField(L, "quality", row.quality);
        SetBooleanField(L, "favorite", row.favorite != 0);
        SetNumberField(L, "category", row.category);
        SetNumberField(L, "inventoryType", row.inventoryType);
        SetBooleanField(L, "soulbound", row.soulbound != 0);
        SetNumberField(L, "durability", row.durability);
        SetNumberField(L, "maxDurability", row.maxDurability);
        SetStringField(L, "link", row.link);
        SetStringField(L, "name", row.name);
        SetStringField(L, "icon", row.icon);
        SetStringField(L, "tag", row.tag);
        lua_rawseti(L, -2, i + 1);
    }

    lua_setfield(L, -2, "rows");
    return 1;
}

static int32_t Script_DigitalStorage_GetCount(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: DigitalStorage_GetCount(itemId)");
        return 0;
    }

    lua_pushnumber(L, CGDigitalStorage::GetCount(static_cast<int32_t>(lua_tonumber(L, 1))));
    return 1;
}

static int32_t Script_DigitalStorage_IsFavorite(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: DigitalStorage_IsFavorite(itemId)");
        return 0;
    }

    if (CGDigitalStorage::IsFavorite(static_cast<int32_t>(lua_tonumber(L, 1)))) {
        lua_pushboolean(L, 1);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_DigitalStorage_GetCraftSource(lua_State* L) {
    lua_pushnumber(L, CGDigitalStorage::GetCraftSource());
    return 1;
}

static int32_t Script_DigitalStorage_GetBagItemGuid(lua_State* L) {
    if (!lua_isnumber(L, 1) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: DigitalStorage_GetBagItemGuid(bag, slot)");
        return 0;
    }

    CGBag_C* bag;
    int32_t slot;
    int32_t bank;
    double index = lua_tonumber(L, 1);
    uint64_t guid = 0;

    // Below 0 are the keyring and the bank's own slots, which are not carried bags
    if (index >= 0.0 && CGContainerInfo::GetLuaBagAndSlot(L, &bag, &slot, &bank) && !bank) {
        guid = bag->GetItemGuid(slot);
    }

    if (guid) {
        lua_pushnumber(L, static_cast<uint32_t>(guid));
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "DigitalStorage_IsAvailable", &Script_DigitalStorage_IsAvailable },
    { "DigitalStorage_Request", &Script_DigitalStorage_Request },
    { "DigitalStorage_GetPage", &Script_DigitalStorage_GetPage },
    { "DigitalStorage_GetCount", &Script_DigitalStorage_GetCount },
    { "DigitalStorage_IsFavorite", &Script_DigitalStorage_IsFavorite },
    { "DigitalStorage_GetCraftSource", &Script_DigitalStorage_GetCraftSource },
    { "DigitalStorage_GetBagItemGuid", &Script_DigitalStorage_GetBagItemGuid },
};

void DigitalStorageRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].m_name, s_ScriptFunctions[i].m_method);
    }
}

void DigitalStorageUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].m_name);
    }
}
