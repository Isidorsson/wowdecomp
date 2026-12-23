#include "WoW/Source/Ui/DigitalStorage.h"
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "Engine/Source/Base/CDataStore.h"
#include "Engine/Source/ConsoleBase/IConsole.h"
#include "Engine/Source/Event/Event.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/Os/TimeManager.h"
#include "WoW/Source/DB/DBClient/DBCacheInstances.h"
#include "WoW/Source/DB/DBClient/DBClient.h"
#include "WoW/Source/DB/Rec/TotemCategoryRec.h"
#include "WoW/Source/Object/ObjectClient/Item_C.h"
#include "WoW/Source/Object/ObjectClient/Player_C.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/Ui/DigitalStoragePacket.h"
#include "WoW/Source/Ui/GameUI.h"
#include "WoW/Source/Ui/QuestLog.h"
#include "WoW/Source/Ui/StorageCounts.h"
#include "WoW/Source/Ui/Types.h"
#include "WoW/Source/WowSvcs/WowSvcsClient/ClientServices.h"

static bool s_available;
static bool s_hasPage;
static DigitalStoragePage s_page;
static StorageCounts s_counts;
static std::unordered_set<int32_t> s_totemCategories;
static std::unordered_set<int32_t> s_favorites;
static uint8_t s_craftSource;

// The stored item that is to be used, from the request until it is in the bags
static constexpr uint32_t USE_CHECK_MS = 50;
static constexpr uint32_t USE_WAIT_MS = 3000;
static uint32_t s_useRequest;
static int32_t s_useItemId;
static uint32_t s_useStartTime;

static void Clear() {
    s_useRequest = 0;
    s_useItemId = 0;
    s_available = false;
    s_hasPage = false;
    s_page = {};
    s_counts.clear();
    s_totemCategories.clear();
    s_favorites.clear();
    s_craftSource = DIGITAL_STORAGE_CRAFT_BAGS;
}

// One quest item is enough: the update is for the whole quest log and asks the server about the quest givers
static void UpdateQuestLog(const std::unordered_set<int32_t>& items) {
    for (int32_t i = 0; i < CGQuestLog::m_numQuest; i++) {
        WOWGUID none = WOWGUID();
        QuestCache* quest = g_questDBCache.GetRecord(CGQuestLog::m_quests[i].m_questId, none, nullptr, nullptr, false);

        if (!quest) {
            continue;
        }

        for (uint32_t j = 0; j < QUEST_COLLECT_ITEMS; j++) {
            int32_t itemId = quest->m_collectItemId[j];

            if (itemId && items.count(itemId)) {
                CGQuestLog::UpdateQuestItem(itemId);
                return;
            }
        }
    }
}

static void SetCounts(const std::vector<DigitalStorageCount>& counts) {
    StorageCounts before = std::move(s_counts);
    s_counts.clear();
    s_totemCategories.clear();

    for (const DigitalStorageCount& count : counts) {
        s_counts[count.entry] += count.count;

        if (count.totemCategory) {
            s_totemCategories.insert(count.totemCategory);
        }
    }

    std::unordered_set<int32_t> changed = CompareStorageCounts(before, s_counts);
    UpdateReagentUses(changed);

    if (ClntObjMgrGetActivePlayerObj()) {
        UpdateQuestLog(changed);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_DIGITAL_STORAGE_COUNTS, nullptr);
}

// A bag item is used by the client, not by the server: it opens the loot window or the quest, asks for a target and
// says what is wrong. The answer to the request comes before the item is in its slot.
static int32_t UseWhenInBags(const void* data, void* param) {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!s_useItemId || !player || OsGetAsyncTimeMs() - s_useStartTime > USE_WAIT_MS) {
        s_useItemId = 0;
        return 1;
    }

    CGItem_C* item = player->m_bag.FindItemOfType(s_useItemId, BAG_SEARCH_BACKPACK | BAG_SEARCH_BAG_SLOTS);

    if (!item || (item->m_itemFlags & CGItem_C::ITEM_CLIENT_FLAGS::ITEM_CLIENT_LOCKED)) {
        EventSetTimer(USE_CHECK_MS, UseWhenInBags, nullptr);
        return 1;
    }

    s_useItemId = 0;
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item->m_obj->m_entryID, none, nullptr, nullptr, false);

    if (stats && stats->m_class == ITEM_CLASS::ITEM_CLASS_GLYPH) {
        FrameScript_SignalEvent(SCRIPT_EVENT_USE_GLYPH, nullptr);
    }

    item->UseItem(&none, 0);
    return 1;
}

int32_t CGDigitalStorage::MessageHandler(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    void* data;
    uint32_t size = msg->m_size - msg->m_read;
    msg->GetDataInSitu(data, size);
    DigitalStorageMessage message;

    if (!ReadDigitalStorageMessage(static_cast<const uint8_t*>(data), data ? size : 0, message)) {
        ConsoleWriteA("SMSG_DIGITAL_STORAGE: malformed message of %u bytes\n", ERROR_COLOR, size);
        return 1;
    }

    if (message.type == DigitalStorageMessage::HELLO) {
        if (!message.enabled) {
            // Not available before SetCounts sends its event, and the old counts only gone after it compared them
            s_available = false;
            SetCounts({});
            Clear();
            return 1;
        }

        s_available = true;
        FrameScript_SignalEvent(SCRIPT_EVENT_DIGITAL_STORAGE_AVAILABLE, nullptr);
        return 1;
    }

    // Sent before a map change and too late for it: the server says hello on the next map and sends these again
    if (!s_available) {
        return 1;
    }

    if (message.type == DigitalStorageMessage::COUNTS) {
        SetCounts(message.counts);
        return 1;
    }

    if (message.type == DigitalStorageMessage::FAVORITES) {
        s_favorites.clear();
        s_favorites.insert(message.favorites.begin(), message.favorites.end());
        FrameScript_SignalEvent(SCRIPT_EVENT_DIGITAL_STORAGE_COUNTS, nullptr);
        return 1;
    }

    if (message.type == DigitalStorageMessage::CRAFTING) {
        s_craftSource = message.craftSource;
        FrameScript_SignalEvent(SCRIPT_EVENT_DIGITAL_STORAGE_COUNTS, nullptr);
        return 1;
    }

    s_page = std::move(message.page);
    s_hasPage = true;

    if (s_useRequest && s_page.request == s_useRequest) {
        s_useRequest = 0;

        if (!s_page.status) {
            s_useStartTime = OsGetAsyncTimeMs();
            EventSetTimer(0, UseWhenInBags, nullptr);
        } else {
            s_useItemId = 0;
        }
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_DIGITAL_STORAGE_PAGE, "%u", s_page.request);
    return 1;
}

void CGDigitalStorage::InitializeGame() {
    ClientServices::SetMessageHandler(SMSG_DIGITAL_STORAGE, CGDigitalStorage::MessageHandler, nullptr);
}

void CGDigitalStorage::ShutdownGame() {
    ClientServices::ClearMessageHandler(SMSG_DIGITAL_STORAGE);
    Clear();
}

void CGDigitalStorage::EnterWorld() {
    UpdateReagentUses(GetStoredItems(s_counts));
}

void CGDigitalStorage::LeaveWorld() {
    // A UI reload leaves the world only for the UI, and the server does not say hello again after it
    if (!CGGameUI::m_currentlyReloadingUI) {
        Clear();
    }
}

bool CGDigitalStorage::IsAvailable() {
    return s_available;
}

const DigitalStoragePage* CGDigitalStorage::GetPage() {
    return s_hasPage ? &s_page : nullptr;
}

int32_t CGDigitalStorage::GetCount(int32_t itemId) {
    return GetStorageCount(s_counts, itemId);
}

bool CGDigitalStorage::IsFavorite(int32_t itemId) {
    return s_favorites.count(itemId) != 0;
}

uint8_t CGDigitalStorage::GetCraftSource() {
    return s_craftSource;
}

bool CGDigitalStorage::HasTotemCategory(int32_t type, int32_t mask) {
    for (int32_t id : s_totemCategories) {
        TotemCategoryRec* category = g_totemCategoryDB.GetRecord(id);

        if (category && category->m_totemCategoryType == type) {
            mask &= ~category->m_totemCategoryMask;

            if (!mask) {
                return true;
            }
        }
    }

    return false;
}

uint32_t CGDigitalStorage::Send(DigitalStorageRequest& request, int32_t itemId) {
    // 0 is the number of a page nobody asked for
    static uint32_t s_lastRequest;

    if (!++s_lastRequest) {
        ++s_lastRequest;
    }

    request.request = s_lastRequest;

    if (request.action == DIGITAL_STORAGE_USE) {
        s_useRequest = request.request;
        s_useItemId = itemId;
    }

    std::vector<uint8_t> data = WriteDigitalStorageRequest(request);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_DIGITAL_STORAGE));
    msg.PutData(data.data(), static_cast<uint32_t>(data.size()));
    msg.Finalize();
    ClientServices::Send2(&msg);
    return request.request;
}
