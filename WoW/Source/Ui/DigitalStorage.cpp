#include "WoW/Source/Ui/DigitalStorage.h"
#include <algorithm>
#include <string>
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
#include "WoW/Source/DB/Rec/ItemRec.h"
#include "WoW/Source/DB/Rec/TotemCategoryRec.h"
#include "WoW/Source/Object/ObjectClient/Item_C.h"
#include "WoW/Source/Object/ObjectClient/Player_C.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/Ui/DigitalStoragePacket.h"
#include "WoW/Source/Ui/GameUI.h"
#include "WoW/Source/Ui/PaperDollInfoFrame.h"
#include "WoW/Source/Ui/QuestLog.h"
#include "WoW/Source/Ui/StorageCounts.h"
#include "WoW/Source/Ui/Types.h"
#include "WoW/Source/Ui/UIMacros.h"
#include "WoW/Source/WowSvcs/WowSvcsClient/ClientServices.h"

static bool s_available;
static bool s_hasPage;
static DigitalStoragePage s_page;
static StorageCounts s_counts;
static std::unordered_set<int32_t> s_totemCategories;
static std::unordered_set<int32_t> s_favorites;
static uint8_t s_craftSource;
static DigitalStorageArrangement s_arrangement;

// The filters of the last browse, for a request that the window did not make: the server answers each with a page
static DigitalStorageRequest s_browse;
static std::string s_browseSearch;

// The stored items that are to be used or put on. One to use is kept until it is in the bags and could be used there.
static constexpr uint32_t USE_CHECK_MS = 50;
static constexpr uint32_t USE_WAIT_MS = 3000;

struct WaitingUse {
    uint32_t request;
    uint8_t action;
    int32_t itemId;
    WOWGUID target;
    uint32_t startTime;  // of the request, and from its answer on of the wait for the item
};

static std::vector<WaitingUse> s_waitingUses;

static void Clear() {
    s_waitingUses.clear();
    s_arrangement = {};
    s_browse = {};
    s_browseSearch.clear();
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

// Those that name an item the client did not know until now. Entering the world does it for all.
static void UpdateMacros() {
    if (CGGameUI::s_inWorld) {
        CGUIMacros::UpdateMacroSpells();
    }
}

static void StoredItemStatsCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (success) {
        CGItem_C::AddNameToCache(id);
        UpdateMacros();
    }
}

// The client knows an item by name once it has an object of it, which a stored one is not. Macros need the name, so it
// comes from the item cache, and what is not in there is asked for.
static void LearnNames(const std::unordered_set<int32_t>& items) {
    for (int32_t itemId : items) {
        WOWGUID none = WOWGUID();

        if (g_itemDBCache.GetRecord(itemId, none, StoredItemStatsCallback, nullptr, true)) {
            CGItem_C::AddNameToCache(itemId);
        }
    }

    if (!items.empty()) {
        UpdateMacros();
    }
}

static void UpdateAmmo(const std::unordered_set<int32_t>& items) {
    // Entering the world counts it anyway
    if (CGGameUI::s_inWorld && items.count(CGCharacterInfo::GetActivePlayerAmmoID(ClntObjMgrGetActivePlayerObj()))) {
        CGCharacterInfo::UpdateInventoryAlerts();
        FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_INVENTORY_CHANGED, "%s", "player");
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
    std::unordered_set<int32_t> added;

    for (int32_t itemId : changed) {
        if (!before.count(itemId)) {
            added.insert(itemId);
        }
    }

    LearnNames(added);
    UpdateItemUses(changed);

    if (ClntObjMgrGetActivePlayerObj()) {
        UpdateQuestLog(changed);
        UpdateAmmo(changed);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_DIGITAL_STORAGE_COUNTS, nullptr);
}

// The server puts these on instead of placing them in the bags to be used. The client's own table has no row for a new
// item, and the cache may not have been asked yet.
static bool IsWearable(int32_t itemId) {
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, none, nullptr, nullptr, false);

    if (stats) {
        return stats->m_inventoryType != INVTYPE_NON_EQUIP;
    }

    ItemRec* rec = g_itemDB.GetRecord(itemId);
    return rec && rec->m_inventoryType != INVTYPE_NON_EQUIP;
}

static std::vector<WaitingUse>::iterator FindWaitingUse(uint32_t request) {
    return std::find_if(s_waitingUses.begin(), s_waitingUses.end(), [request](const WaitingUse& use) {
        return use.request == request;
    });
}

// A bag item is used by the client, not by the server: it opens the loot window or the quest, asks for a target and
// says what is wrong. The answer to the request comes before the item is in its slot. param is the number of the
// request; its use is gone when the world was left in the meantime.
static int32_t UseWhenInBags(const void* data, void* param) {
    auto use = FindWaitingUse(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(param)));

    if (use == s_waitingUses.end()) {
        return 1;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player || OsGetAsyncTimeMs() - use->startTime > USE_WAIT_MS) {
        s_waitingUses.erase(use);
        return 1;
    }

    CGItem_C* item = player->m_bag.FindItemOfType(use->itemId, BAG_SEARCH_BACKPACK | BAG_SEARCH_BAG_SLOTS);
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(use->itemId, none, nullptr, nullptr, false);

    // An item without stats does nothing when it is used; its object has asked for them
    if (!item || !stats || (item->m_itemFlags & CGItem_C::ITEM_CLIENT_FLAGS::ITEM_CLIENT_LOCKED)) {
        EventSetTimer(USE_CHECK_MS, UseWhenInBags, param);
        return 1;
    }

    // Not in the list any more when an event of the use makes Lua ask for the next one
    WOWGUID target = use->target;
    s_waitingUses.erase(use);

    if (stats->m_class == ITEM_CLASS::ITEM_CLASS_GLYPH) {
        FrameScript_SignalEvent(SCRIPT_EVENT_USE_GLYPH, nullptr);
    }

    item->UseItem(&target, 0);
    return 1;
}

static void AnswerWaitingUse(const DigitalStoragePage& page) {
    auto use = FindWaitingUse(page.request);

    if (use == s_waitingUses.end()) {
        return;
    }

    if (page.status || use->action != DIGITAL_STORAGE_USE || IsWearable(use->itemId)) {
        s_waitingUses.erase(use);
        return;
    }

    use->startTime = OsGetAsyncTimeMs();
    EventSetTimer(0, UseWhenInBags, reinterpret_cast<void*>(static_cast<uintptr_t>(use->request)));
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

    if (message.type == DigitalStorageMessage::ARRANGEMENT) {
        s_arrangement = std::move(message.arrangement);
        FrameScript_SignalEvent(SCRIPT_EVENT_DIGITAL_STORAGE_ARRANGEMENT, nullptr);
        return 1;
    }

    if (message.type == DigitalStorageMessage::CHANGED) {
        FrameScript_SignalEvent(SCRIPT_EVENT_DIGITAL_STORAGE_CHANGED, nullptr);
        return 1;
    }

    s_page = std::move(message.page);
    s_hasPage = true;
    AnswerWaitingUse(s_page);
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
    UpdateMacros();
    UpdateItemUses(GetStoredItems(s_counts));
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

const DigitalStorageArrangement* CGDigitalStorage::GetArrangement() {
    return s_available ? &s_arrangement : nullptr;
}

int32_t CGDigitalStorage::GetCount(int32_t itemId) {
    return GetStorageCount(s_counts, itemId);
}

int32_t CGDigitalStorage::GetLimitCategoryCount(int32_t category) {
    int32_t total = 0;

    for (const auto& [itemId, count] : s_counts) {
        WOWGUID none = WOWGUID();
        ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, none, nullptr, nullptr, false);

        if (stats && static_cast<int32_t>(stats->m_itemLimitCategory) == category) {
            total += count;
        }
    }

    return total;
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

// The server may leave a request without an answer
static void ForgetOldUses() {
    uint32_t now = OsGetAsyncTimeMs();
    s_waitingUses.erase(std::remove_if(s_waitingUses.begin(), s_waitingUses.end(), [now](const WaitingUse& use) {
        return now - use.startTime > USE_WAIT_MS;
    }), s_waitingUses.end());
}

uint32_t CGDigitalStorage::Send(DigitalStorageRequest& request, int32_t itemId) {
    // 0 is the number of a page nobody asked for
    static uint32_t s_lastRequest;

    if (!++s_lastRequest) {
        ++s_lastRequest;
    }

    request.request = s_lastRequest;

    if (request.action == DIGITAL_STORAGE_BROWSE) {
        s_browse.offset = request.offset;
        s_browse.pageSize = request.pageSize;
        s_browse.category = request.category;
        s_browse.sort = request.sort;
        s_browse.flags = request.flags;
        s_browseSearch = request.search;
    }

    if (itemId && (request.action == DIGITAL_STORAGE_USE || request.action == DIGITAL_STORAGE_EQUIP)) {
        WOWGUID target;
        target.m_guid = request.target;
        ForgetOldUses();
        s_waitingUses.push_back({ request.request, request.action, itemId, target, OsGetAsyncTimeMs() });
    }

    std::vector<uint8_t> data = WriteDigitalStorageRequest(request);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_DIGITAL_STORAGE));
    msg.PutData(data.data(), static_cast<uint32_t>(data.size()));
    msg.Finalize();
    ClientServices::Send2(&msg);
    return request.request;
}

// Whether one of this item is on its way
static bool IsAskedFor(int32_t itemId) {
    ForgetOldUses();
    return std::any_of(s_waitingUses.begin(), s_waitingUses.end(), [itemId](const WaitingUse& use) {
        return use.itemId == itemId;
    });
}

// A stack of this item without saying which: the client knows only how many are stored
static void SendForItem(DigitalStorageRequest& request, int32_t itemId) {
    request.count = itemId;
    request.offset = s_browse.offset;
    request.pageSize = s_browse.pageSize ? s_browse.pageSize : 1;
    request.category = s_browse.category;
    request.sort = s_browse.sort;
    request.flags = s_browse.flags;
    request.search = s_browseSearch.c_str();
    CGDigitalStorage::Send(request, itemId);
}

void CGDigitalStorage::UseStoredItem(int32_t itemId, const WOWGUID& target) {
    if (!CGDigitalStorage::GetCount(itemId)) {
        return;
    }

    if (IsWearable(itemId)) {
        CGDigitalStorage::EquipStoredItem(itemId, -1);
        return;
    }

    // The item is used later and not from Lua, so an addon has to be stopped here where the use of a carried one would be
    if (CGItem_C::GetUseSpell(itemId) && !CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_CAST_SPELL)) {
        return;
    }

    if (!IsAskedFor(itemId)) {
        DigitalStorageRequest request;
        request.action = DIGITAL_STORAGE_USE;
        request.target = target.m_guid;
        SendForItem(request, itemId);
    }
}

void CGDigitalStorage::EquipStoredItem(int32_t itemId, int32_t slot) {
    if (!CGDigitalStorage::GetCount(itemId) || !CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_EQUIP_ITEM)) {
        return;
    }

    if (!IsAskedFor(itemId)) {
        DigitalStorageRequest request;
        request.action = DIGITAL_STORAGE_EQUIP;

        if (slot >= 0) {
            request.destBag = INVENTORY_BAG_PLAYER;
            request.destSlot = static_cast<uint8_t>(slot);
        }

        SendForItem(request, itemId);
    }
}
