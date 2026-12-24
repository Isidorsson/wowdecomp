#ifndef WOW_SOURCE_UI_ACCOUNTBANK_H
#define WOW_SOURCE_UI_ACCOUNTBANK_H

#include <cstdint>
#include "WoW/Source/Net/Types.h"

class CDataStore;
struct AccountBankRequest;
struct AccountBankTab;

// Not in the original. The bank that all characters of the game account share. The client knows its size and the last
// tab that was asked for, and how much of every item this character can take from it. Only the recipes of professions use
// that; for all else what is in it does not count as carried. Nothing is known before the server says that it has one,
// and everything is forgotten on leaving the world.
class CGAccountBank {
    public:
    static void InitializeGame();
    static void ShutdownGame();
    static void EnterWorld();
    static void LeaveWorld();

    static bool IsAvailable();
    static uint32_t GetNumTabs();  // 0 when not available
    static uint32_t GetSlotsPerTab();
    static const AccountBankTab* GetTab();  // null before the first one
    static int32_t GetCount(int32_t itemId);

    // Gives the request its number and returns it; the tab that answers carries the same one
    static uint32_t Send(AccountBankRequest& request);

    private:
    static int32_t MessageHandler(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
};

void AccountBankRegisterScriptFunctions();
void AccountBankUnregisterScriptFunctions();

#endif
