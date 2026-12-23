#ifndef WOW_SOURCE_UI_DIGITALSTORAGE_H
#define WOW_SOURCE_UI_DIGITALSTORAGE_H

#include <cstdint>
#include "WoW/Source/Net/Types.h"

class CDataStore;
struct DigitalStoragePage;
struct DigitalStorageRequest;

// Not in the original. The player's storage on the server: items without a bag slot. The client knows the last page of
// it that was asked for, and how much of every item is in it, which counts as carried where the server takes it from
// there: reagents, tools, quest items. Nothing is known before the server says that it has a storage, and everything
// is forgotten on leaving the world.
class CGDigitalStorage {
    public:
    static void InitializeGame();
    static void ShutdownGame();
    static void EnterWorld();
    static void LeaveWorld();

    static bool IsAvailable();
    static const DigitalStoragePage* GetPage();  // null before the first one
    static int32_t GetCount(int32_t itemId);
    static bool IsFavorite(int32_t itemId);  // the server leaves these in the bags
    static uint8_t GetCraftSource();  // DIGITAL_STORAGE_CRAFT_SOURCE: where the server takes the materials of a recipe first

    // Whether the stored items of this type have every bit that is left in mask
    static bool HasTotemCategory(int32_t type, int32_t mask);

    // Gives the request its number and returns it; the page that answers carries the same one.
    // itemId is for DIGITAL_STORAGE_USE: the server puts one of these in the bags, and it is used from there.
    static uint32_t Send(DigitalStorageRequest& request, int32_t itemId = 0);

    private:
    static int32_t MessageHandler(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
};

void DigitalStorageRegisterScriptFunctions();
void DigitalStorageUnregisterScriptFunctions();

#endif
