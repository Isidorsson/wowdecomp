#ifndef WOW_SOURCE_UI_STORAGESCRIPTVALUES_H
#define WOW_SOURCE_UI_STORAGESCRIPTVALUES_H

#include <cmath>
#include <cstdint>
#include <string>
#include "Engine/Source/FrameScript/FrameScript.h"
#include "WoW/Common/ComponentCore/Types.h"
#include "WoW/Source/Object/Container.h"

// Not in the original. What the Lua functions of the digital storage and the account bank share. function is the name
// for the error message.

// The argument at index as a whole number in [low, high]
inline uint32_t GetWholeArgument(lua_State* L, const char* function, int32_t index, const char* name, uint32_t low, uint32_t high) {
    double value = lua_isnumber(L, index) ? lua_tonumber(L, index) : -1.0;

    if (!(value >= low && value <= high) || value != floor(value)) {
        luaL_error(L, "%s: %s must be a whole number from %d to %f", function, name, static_cast<int32_t>(low), static_cast<double>(high));
    }

    return static_cast<uint32_t>(value);
}

// The same, but nil gives missing
inline uint32_t GetWholeArgument(lua_State* L, const char* function, int32_t index, const char* name, uint32_t low, uint32_t high, uint32_t missing) {
    return lua_isnoneornil(L, index) ? missing : GetWholeArgument(L, function, index, name, low, high);
}

// Lua counts slots from 1 and the backpack is bag 0; for the server the backpack is part of the player's own slots.
// False, and bag and slot untouched, when both arguments are nil.
inline bool GetBagSlotArguments(lua_State* L, const char* function, int32_t bagIndex, const char* bagName, int32_t slotIndex, const char* slotName, uint8_t& bag, uint8_t& slot) {
    if (lua_isnoneornil(L, bagIndex) != lua_isnoneornil(L, slotIndex)) {
        luaL_error(L, "%s: %s and %s go together", function, bagName, slotName);
    }

    if (lua_isnoneornil(L, bagIndex)) {
        return false;
    }

    uint32_t luaBag = GetWholeArgument(L, function, bagIndex, bagName, 0, INVSLOT_BAG3 - INVSLOT_BAG0 + 1);
    uint32_t luaSlot = GetWholeArgument(L, function, slotIndex, slotName, 1, luaBag ? CGContainer::MAX_SLOTS : BACKPACK_LAST - BACKPACK_FIRST + 1) - 1;
    bag = static_cast<uint8_t>(luaBag ? INVSLOT_BAG0 + luaBag - 1 : INVENTORY_BAG_PLAYER);
    slot = static_cast<uint8_t>(luaBag ? luaSlot : BACKPACK_FIRST + luaSlot);
    return true;
}

// These set a field of the table on top of the stack
inline void SetNumberField(lua_State* L, const char* key, uint32_t value) {
    lua_pushnumber(L, value);
    lua_setfield(L, -2, key);
}

inline void SetBooleanField(lua_State* L, const char* key, bool value) {
    lua_pushboolean(L, value);
    lua_setfield(L, -2, key);
}

inline void SetStringField(lua_State* L, const char* key, const std::string& value) {
    lua_pushstring(L, value.c_str());
    lua_setfield(L, -2, key);
}

#endif
