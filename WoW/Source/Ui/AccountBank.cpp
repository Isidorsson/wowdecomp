#include "WoW/Source/Ui/AccountBank.h"
#include <utility>
#include <vector>
#include "Engine/Source/Base/CDataStore.h"
#include "Engine/Source/ConsoleBase/IConsole.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "WoW/Source/Ui/AccountBankPacket.h"
#include "WoW/Source/Ui/GameUI.h"
#include "WoW/Source/Ui/StorageCounts.h"
#include "WoW/Source/Ui/Types.h"
#include "WoW/Source/WowSvcs/WowSvcsClient/ClientServices.h"

static bool s_available;
static uint32_t s_numTabs;
static uint32_t s_slotsPerTab;
static bool s_hasTab;
static AccountBankTab s_tab;
static StorageCounts s_counts;

static void Clear() {
    s_available = false;
    s_numTabs = 0;
    s_slotsPerTab = 0;
    s_hasTab = false;
    s_tab = {};
    s_counts.clear();
}

static void SetCounts(const std::vector<AccountBankCount>& counts) {
    StorageCounts before = std::move(s_counts);
    s_counts.clear();

    for (const AccountBankCount& count : counts) {
        s_counts[count.entry] = count.count;
    }

    UpdateItemUses(CompareStorageCounts(before, s_counts));
    FrameScript_SignalEvent(SCRIPT_EVENT_ACCOUNT_BANK_COUNTS, nullptr);
}

int32_t CGAccountBank::MessageHandler(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    void* data;
    uint32_t size = msg->m_size - msg->m_read;
    msg->GetDataInSitu(data, size);
    AccountBankMessage message;

    if (!ReadAccountBankMessage(static_cast<const uint8_t*>(data), data ? size : 0, message)) {
        ConsoleWriteA("SMSG_ACCOUNT_BANK: malformed message of %u bytes\n", ERROR_COLOR, size);
        return 1;
    }

    if (message.type == AccountBankMessage::HELLO) {
        if (!message.enabled) {
            // Not available before SetCounts sends its event, and the old counts only gone after it compared them
            s_available = false;
            SetCounts({});
            Clear();
            return 1;
        }

        s_available = true;
        s_numTabs = message.tabs;
        s_slotsPerTab = message.slotsPerTab;
        FrameScript_SignalEvent(SCRIPT_EVENT_ACCOUNT_BANK_AVAILABLE, nullptr);
        return 1;
    }

    // Sent before a map change and too late for it: the server says hello on the next map, and the window asks again
    if (!s_available) {
        return 1;
    }

    if (message.type == AccountBankMessage::COUNTS) {
        SetCounts(message.counts);
        return 1;
    }

    s_tab = std::move(message.tab);

    // 0 when the bank did not look
    if (s_tab.tabs) {
        s_numTabs = s_tab.tabs;
    }

    s_hasTab = true;
    FrameScript_SignalEvent(SCRIPT_EVENT_ACCOUNT_BANK_TAB, "%u", s_tab.request);
    return 1;
}

void CGAccountBank::InitializeGame() {
    ClientServices::SetMessageHandler(SMSG_ACCOUNT_BANK, CGAccountBank::MessageHandler, nullptr);
}

void CGAccountBank::ShutdownGame() {
    ClientServices::ClearMessageHandler(SMSG_ACCOUNT_BANK);
    Clear();
}

void CGAccountBank::EnterWorld() {
    UpdateItemUses(GetStoredItems(s_counts));
}

void CGAccountBank::LeaveWorld() {
    // A UI reload leaves the world only for the UI, and the server does not say hello again after it
    if (!CGGameUI::m_currentlyReloadingUI) {
        Clear();
    }
}

bool CGAccountBank::IsAvailable() {
    return s_available;
}

uint32_t CGAccountBank::GetNumTabs() {
    return s_numTabs;
}

uint32_t CGAccountBank::GetSlotsPerTab() {
    return s_slotsPerTab;
}

const AccountBankTab* CGAccountBank::GetTab() {
    return s_hasTab ? &s_tab : nullptr;
}

int32_t CGAccountBank::GetCount(int32_t itemId) {
    return GetStorageCount(s_counts, itemId);
}

uint32_t CGAccountBank::Send(AccountBankRequest& request) {
    // 0 is not a request number for the server
    static uint32_t s_lastRequest;

    if (!++s_lastRequest) {
        ++s_lastRequest;
    }

    request.request = s_lastRequest;
    std::vector<uint8_t> data = WriteAccountBankRequest(request);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ACCOUNT_BANK));
    msg.PutData(data.data(), static_cast<uint32_t>(data.size()));
    msg.Finalize();
    ClientServices::Send2(&msg);
    return request.request;
}
