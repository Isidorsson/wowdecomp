#ifndef WOW_SOURCE_UI_DIGITALSTORAGE_H
#define WOW_SOURCE_UI_DIGITALSTORAGE_H

#include <cstdint>
#include "WoW/Source/Net/Types.h"
#include "WoW/Source/Object/WGUID.h"

class CDataStore;
struct DigitalStorageArrangement;
struct DigitalStoragePage;
struct DigitalStorageRequest;

// Not in the original. The player's storage on the server: items without a bag slot. The client knows the last page of
// it that was asked for, and how much of every item is in it, which counts as carried where the server takes it from
// there: reagents, tools, quest items, action buttons, ammunition, limits of unique items. Nothing is known before the
// server says that it has a storage, and everything is forgotten on leaving the world.
class CGDigitalStorage {
    public:
    static void InitializeGame();
    static void ShutdownGame();
    static void EnterWorld();
    static void LeaveWorld();

    static bool IsAvailable();
    static const DigitalStoragePage* GetPage();  // null before the first one
    static const DigitalStorageArrangement* GetArrangement();  // null when not available
    static int32_t GetCount(int32_t itemId);
    static int32_t GetLimitCategoryCount(int32_t category);  // of the items that the client knows
    static bool IsFavorite(int32_t itemId);  // these come first in the list
    static uint8_t GetCraftSource();  // DIGITAL_STORAGE_CRAFT_SOURCE: where the server takes the materials of a recipe first

    // Whether the stored items of this type have every bit that is left in mask
    static bool HasTotemCategory(int32_t type, int32_t mask);

    // Gives the request its number and returns it; the page that answers carries the same one.
    // itemId is for DIGITAL_STORAGE_USE: the server puts one of these in the bags, and it is used from there on target.
    static uint32_t Send(DigitalStorageRequest& request, int32_t itemId = 0);

    // For an item that is in no bag: any stored one of its kind. They do nothing when none is stored or when one was
    // asked for already. slot is a slot of the character, or -1 for any that fits.
    static void UseStoredItem(int32_t itemId, const WOWGUID& target);
    static void EquipStoredItem(int32_t itemId, int32_t slot);

    private:
    static int32_t MessageHandler(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
};

void DigitalStorageRegisterScriptFunctions();
void DigitalStorageUnregisterScriptFunctions();

#endif
