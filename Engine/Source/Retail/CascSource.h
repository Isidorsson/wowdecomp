#ifndef ENGINE_SOURCE_RETAIL_CASCSOURCE_H
#define ENGINE_SOURCE_RETAIL_CASCSOURCE_H

#include <cstdint>
#include <filesystem>
#include <functional>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <vector>
#include "Engine/Source/Retail/AnimationFallbacks.h"
#include "Engine/Source/Retail/BrowserMarshal.h"
#include "Engine/Source/Retail/BakeWarp.h"
#include "Engine/Source/Retail/CacheBudget.h"
#include "Engine/Source/Retail/DecodedCache.h"
#include "Engine/Source/Retail/HelmFit.h"
#include "Engine/Source/Retail/MemoryCache.h"
#include "Engine/Source/Retail/ModelSkins.h"
#include "Engine/Source/Retail/PrefetchSchedule.h"
#include "Engine/Source/Retail/RetailConfig.h"
#include "Engine/Source/Retail/RetailDisplays.h"
#include "Engine/Source/Retail/RetailItemDisplays.h"
#include "Engine/Source/Retail/RetailNpcDisplay.h"
#include "Engine/Source/Retail/RetailPath.h"
#include "Engine/Source/Retail/RetailPlayerLook.h"
#include "Engine/Source/Retail/RetailPlayerSkin.h"
#include "Engine/Source/Retail/RetailRaces.h"
#include "Engine/Source/Model2/M2WindTables.h"

namespace Retail {

struct ConvertedModel;
struct BodyMatchResult;

// A player of an appearance on its race's retail body (RetailPlayerBody.h): the body and the look its choices show.
struct PlayerBodyPlan {
    uint32_t retailModelId = 0;   // The body's retail CreatureModelData id.
    uint32_t fileDataId = 0;      // Its model.
    uint32_t layout = 0;          // Its CharComponentTextureLayout.
    std::vector<TextureLayer> layers;
    NpcLook look;
};

// Small decoded originals kept in memory (icons, mostly): their cap and the largest file kept.
constexpr uint64_t MEMORY_CACHE_CAP = 10 << 20;
constexpr uint32_t MEMORY_ENTRY_LIMIT = 64 << 10;

// What ExportSeed wrote and left out.
struct SeedReport {
    uint32_t files = 0;     // Entries written to the seed folder.
    uint32_t skipped = 0;   // Display ids left out: retail has no such display, or a file it needs could not be read.
    std::string error;      // The first file that could not be read or written; empty when none failed.
};

// Serves retail/<FileDataID> paths and aliased stock paths from one pinned CASC build. Reads come from the read-only
// seed or the decoded cache when possible; a miss opens the storage (online: downloads build metadata) and blocks.
// Retail models (MD21) are converted to 3.3.5 once per converter version and kept in the converted cache, and
// the skin names the client derives from them (MakeSkinFileName) are routed to the skins their SFID lists, served
// from that conversion.
class CascSource {
    public:
    // Process-wide source configured from WOW_RETAIL_CONFIG, else Data/Retail/RetailCasc.ini. Without a
    // config file it handles nothing; a broken one leaves ConfigError() set.
    static CascSource& Instance();

    CascSource();
    ~CascSource();
    CascSource(const CascSource&) = delete;
    CascSource& operator=(const CascSource&) = delete;

    bool Configure(const std::filesystem::path& configPath, std::string& error);
    bool Configured() const { return this->m_configured; }
    const std::string& ConfigError() const { return this->m_configError; }
    // Why retail files are not loading: a broken config or the last failed storage open. Empty when neither happened,
    // including on a client with no config, which is meant to run without retail assets.
    std::string Problem();
    // Stock unless configured: which source draws a stock creature display id (RetailDisplayChoice.h).
    CreatureDisplays CreatureDisplayMode() const { return this->m_configured ? this->m_config.creatureDisplays : CreatureDisplays::Stock; }
    // Stock unless configured: which body a player draws on (RetailPlayerBody.h).
    PlayerBodies PlayerBodyMode() const { return this->m_configured ? this->m_config.playerBodies : PlayerBodies::Stock; }

    // Starts the one-time loads a first use would otherwise wait for, on workers: the display and NPC tables, the animation
    // fallbacks and the storage a first decoded-cache miss opens. Callers that arrive before one finishes wait for
    // it. Also deletes the caches of the product's other builds. Once, after the warning sink is set: the workers
    // warn through it.
    void Preload();

    // Cheap and lock-free: called on every SFile open.
    bool Handles(const char* name) const;
    // A converted model, or a cached original that is not a retail model, is found without reading it; anything
    // else is read, and what it read is handed to the open that follows (Read of the same name).
    bool Exists(const char* name, std::string& error);
    bool IsCached(const char* name, uint32_t& size);
    bool Read(const char* name, std::vector<uint8_t>& bytes, std::string& error);

    // Retail's wind rows (WindSettings, Weather, AreaTable) for the model physics' wind. Blocks on the storage: call
    // it off the main thread.
    bool LoadWindTables(M2Wind::Tables& out, std::string& error);

    // The retail creature displays of the pinned build, read with the default skins on first use. Null without a
    // configured storage or when the creature tables fail, which a warning explains.
    const RetailDisplays* Displays();
    const RetailItemDisplays* ItemDisplays();

    // The retail NPC tables (Extra rows, their items and customization), read on first use. Null without a configured
    // storage or when a table fails, which a warning explains; still-locked rows are skipped with one warning a table.
    const RetailNpcTables* NpcTables();

    // Whether the installed body of race and sex is the HD port of the retail HD body (BodyMatchRatio at least
    // BODY_MATCH_THRESHOLD), so HD bakes can be warped onto it. Matched once per body and kept in the converted cache
    // (BodyMatchCache.h), so a later session reads the match. Main thread: the body is read from the client's archives.
    bool InstalledBodyFits(uint32_t race, uint32_t sex);

    // Prepares a retail creature display for a preview that may follow (the retail browser's selection) on a worker,
    // once it has been the latest request for PREFETCH_REST_MS: the body match its plan needs, its warped bake, and its
    // models converted and textures read into the caches. The worker only fills caches; an older request stops at
    // its next step. Main thread: the installed bodies the plan names are read here, from the client's archives.
    void Prefetch(uint32_t displayId);
    // Whether the worker has prepared displayId (ready), is preparing or about to (pending), or neither (idle): a
    // preview loads it once ready, so its model is read from the caches instead of converted on the main thread.
    PrefetchSchedule::State PrefetchState(uint32_t displayId);

    // The retail races (ChrRaces with their body displays), read on first use; null as NpcTables is.
    const RetailRaces* Races();

    // The retail body and look of a player of appearance (CascSourcePlayer.cpp), from the race, display, NPC and
    // player tables; false with the reason when one is missing.
    bool PlayerBody(const PlayerAppearance& appearance, PlayerBodyPlan& plan, std::string& error);

    // Whether any player of race and sex can be drawn on its retail body: the body reads, and every texture a look may
    // show is held or can be fetched; false with the reason.
    bool PlayerBodyDraws(uint32_t race, uint32_t sex, std::string& error);

    // Prepares players that may be drawn soon (the character list), in order, on a worker: their body's check, its
    // converted model (about 50 MB, held until the first read of it) and their composed skins. A later call replaces what
    // is still waiting and drops the held models it does not name; an empty one drops them all, and the skins composed.
    // One drawn while the worker prepares it waits for the worker instead of doing the work again.
    void PrefetchPlayers(const std::vector<PlayerAppearance>& players);
    // PrefetchPlayers for characters whose look is not known yet (the creation screen's other races): the checks and
    // models only. A model read before is held again, as that screen lets go of a race's body when another is chosen.
    void PrefetchPlayerBodies(const std::vector<PlayerAppearance>& players);

    // The geoset ids of a retail model's first view (its SFID skin), read once per model; empty when unreadable,
    // which a warning explains.
    const std::vector<uint32_t>& ModelGeosets(uint32_t fileDataId);

    // The retail browser's search index (RetailIndex.h). The first call starts building it on a worker and every call
    // returns at once: Building until it is ready, then Ready with the index, or Failed with the reason (also warned).
    // Idle without a configured storage.
    BrowserIndexView BrowserIndex();

    // Where a read reports data it dropped but did not fail on, such as a missing .anim file.
    void SetWarningSink(std::function<void(const std::string&)> sink) { this->m_warn = std::move(sink); }
    void Warn(const std::string& message) const;

    // Reads a file from the client's own archives: the bodies a race-named helm is fitted to. Without it, helms
    // are fitted by the table.
    using StockReader = std::function<bool(const std::string& path, std::vector<uint8_t>& bytes)>;
    void SetStockReader(StockReader reader) { this->m_readStock = std::move(reader); }

    // Opens the CASC storage: its CascLib handle, or null with the reason. CascLib's by default; tests replace it.
    using StorageOpener = std::function<void*(std::string& error)>;
    void SetStorageOpener(StorageOpener opener) { this->m_openStorage = std::move(opener); }

    // Reads the files (a browser page's icons) on a worker, in order, so they land in the decoded and memory caches; a
    // later call replaces what is still queued. IconPending is whether one is queued or being read: a read of it now
    // would wait on the disk or the storage.
    void PrefetchIcons(const std::vector<uint32_t>& fileDataIds);
    bool IconPending(uint32_t fileDataId) const;

    // Writes a seed for the retail displays the server uses: the decoded originals the client reads to draw them, as
    // a player's source would find them in its seed folder (RetailCasc.ini seed=), plus the DB2 tables that load
    // displays. The files are read through this source, so what it lacks is fetched. Models are walked from their
    // originals, not from what a read touches: a converted model is answered from the converted cache. Ids retail
    // lacks are left out and warned about. The caller drops the ids its own DBCs have, which draw from them
    // (stock rows win). Needs the installed bodies, read on the main thread, when a display's bake is warped.
    SeedReport ExportSeed(const std::vector<uint32_t>& creatureDisplayIds, const std::vector<uint32_t>& itemDisplayIds, const std::filesystem::path& folder);

    private:
    class SeedJob;

    // Every view's skin as the model's conversion converted it, shared by the model's dependencies.
    using ConvertedSkins = std::vector<std::vector<uint8_t>>;

    // A skin the client names after a converted model.
    struct Dependency {
        uint32_t skin;
        uint32_t model;
        uint32_t view;
        std::shared_ptr<ConvertedSkins> converted;   // Until one of the model's skins is read.
        bool npcBody = false;                         // The model was converted as an NPC body.
    };

    // A race-named helm resolves to the file RetailItemDisplays::RaceFile chooses, which reads the item tables.
    bool Resolve(const std::string& normalized, uint32_t& fileDataId, std::string& error);
    bool FindDependency(const std::string& normalized, Dependency& dependency) const;
    bool IsServableUnread(uint32_t fileDataId);
    bool ReadModel(const std::string& normalized, std::vector<uint8_t>& bytes, std::string& error);
    // A model's conversion, kept at cachePath; as an NPC body (playerBody) a player race model converts too.
    struct Conversion {
        uint32_t fileDataId;
        std::filesystem::path cachePath;
        bool playerBody;
    };
    bool Convert(const Conversion& conversion, const std::vector<uint8_t>& file, ConvertedModel& model, std::string& error);
    bool Serve(const std::string& normalized, const Conversion& conversion, ConvertedModel& model, std::vector<uint8_t>& bytes, std::string& error);
    Conversion ConversionFor(const std::string& normalized, uint32_t fileDataId) const;
    bool ResolveRaceFile(const RaceFileRequest& request, uint32_t& fileDataId, std::string& error);
    bool LoadRaceTables(std::string& error);
    bool ReadSkin(const std::string& normalized, const Dependency& dependency, std::vector<uint8_t>& bytes, std::string& error);
    bool TakeConvertedSkin(const std::string& normalized, std::vector<uint8_t>& bytes);
    // An installed body matched to its retail HD body, once: whether it fits, and the warp HD bakes take onto it.
    struct NpcBody {
        bool fits = false;
        BakeWarp warp;
        bool hasBase = false;
        Image base;   // The installed base skin, for the triangles the bake has no texels for.
    };
    // The installed body's files, read on the main thread (SFile) for a match that may run on a worker.
    struct StockBody {
        bool read = false;
        std::vector<uint8_t> model;
        std::vector<uint8_t> skin;
        std::vector<uint8_t> base;   // Empty when unreadable.
    };
    // Matched by whichever thread comes first; the other waits for it.
    struct BodySlot {
        std::once_flag matched;
        std::atomic<bool> done { false };
        NpcBody body;
    };
    BodySlot& BodySlotFor(uint32_t race, uint32_t sex);
    const NpcBody& BodyFor(uint32_t race, uint32_t sex);
    const NpcBody& BodyFrom(uint32_t race, uint32_t sex, const StockBody& stock);
    StockBody ReadStockBody(uint32_t race, uint32_t sex);
    NpcBody MatchBody(uint32_t race, uint32_t sex, const StockBody& stock);
    bool MatchStockBody(uint32_t race, uint32_t sex, const StockBody& stock, BodyMatchResult& match);
    bool ReadRetailBody(uint32_t fileDataId, BodyMesh& mesh, std::string& error);
    void DecodeBaseSkin(uint32_t race, uint32_t sex, const StockBody& stock, NpcBody& body);
    // The prefetch worker (CascSourcePrefetch.cpp).
    std::vector<std::pair<uint32_t, uint32_t>> PlannedBodies(uint32_t displayId);
    void PrefetchLoop();
    bool PrefetchCurrent(uint64_t generation);
    void PrefetchDisplay(uint32_t displayId, uint64_t generation);
    void PrefetchNpc(const RetailDisplay& display, uint64_t generation);
    void PrefetchItems(const NpcExtra& extra, uint32_t race, uint64_t generation);
    bool PrefetchBodyFits(uint32_t race, uint32_t sex, bool& unknown);
    void PrefetchModel(const Conversion& conversion);
    void PrefetchFile(uint32_t fileDataId);
    void StopPrefetch();
    bool ReadWarpedBake(const WarpedBakeRequest& request, std::vector<uint8_t>& bytes, std::string& error);
    bool LoadNpcTables(std::string& error);
    bool LoadPlayerTables(std::string& error);
    bool HasPlayerTables();
    const RetailRace* PlayerRace(uint32_t raceId, uint32_t sex, std::string& error);
    bool CheckPlayerBody(uint32_t race, uint32_t sex, std::string& error);
    // A player's composed skin (PlayerSkinName), kept in memory once composed.
    bool ReadPlayerSkin(const PlayerAppearance& appearance, std::vector<uint8_t>& bytes, std::string& error);
    bool ComposePlayerSkin(const std::string& name, const PlayerAppearance& appearance, std::vector<uint8_t>& bytes, std::string& error);
    WornDisplays WornDisplaysOf(const std::string& name, const WornItems& items);
    // A player to prepare; bodyOnly as PrefetchPlayerBodies prepares it.
    struct PlayerAhead {
        PlayerAppearance appearance;
        bool bodyOnly;
    };
    void QueuePlayers(const std::vector<PlayerAppearance>& players, bool bodyOnly);
    void PlayerPrefetchLoop();
    void PrefetchPlayer(const PlayerAhead& player);
    void HoldPlayerModel(const Conversion& conversion, bool again);
    bool TakePlayerModel(const Conversion& conversion, ConvertedModel& model);
    void KeepPlayerModels(const std::deque<PlayerAhead>& players);
    void DropPlayers();
    void StopPlayerPrefetch();
    // The guild tabard tables, read on first use; null when they did not load (guild designs then draw nothing).
    const RetailGuildTabards* GuildTabards();
    // The helm fit of a stock race and gender, chosen once.
    HelmFit FitFor(uint32_t race, uint32_t gender);
    HelmFit ChooseFit(uint32_t race, uint32_t gender);
    bool ReadOriginal(uint32_t fileDataId, std::vector<uint8_t>& bytes, std::string& error);
    // Whether a read of the file needs no storage, without reading it.
    bool Holds(uint32_t fileDataId);
    // A .db2 table: blocks encrypted with a missing key come back zero-filled, which Db2Table skips by section.
    bool ReadTable(uint32_t fileDataId, std::vector<uint8_t>& bytes, std::string& error);
    bool ReadCached(uint32_t fileDataId, uint32_t openFlags, std::vector<uint8_t>& bytes, std::string& error);
    bool ReadTables(const std::vector<std::pair<uint32_t, Db2Table*>>& tables, std::string& error);
    const AnimationFallbacks* Fallbacks();
    const ModelSkins* Skins();
    void ReadDisplayTables();
    bool LoadCreatureTables(std::string& error);
    bool LoadItemTables(std::string& error);
    // Once, without m_storageMutex: a caller that arrives during an open waits for it and shares its outcome; a
    // failed open is tried again by the next caller.
    bool OpenStorage(std::string& error);
    void KeepForOpen(const std::string& normalized, std::vector<uint8_t> bytes);
    bool TakeKept(const std::string& normalized, std::vector<uint8_t>& bytes);
    // The icon prefetch worker (CascSourceStorage.cpp), apart from the display prefetch.
    void IconPrefetchLoop();
    void StopIconPrefetch();
    bool LoadBrowserIndex(std::string& error);
    bool LoadBrowserStats(std::string& error);
    bool LoadArmourTables(ArmourTables& tables, std::string& error);
    BrowserLookups BrowserDisplayLookups();
    bool ReadStorage(uint32_t fileDataId, uint32_t openFlags, std::vector<uint8_t>& bytes, std::string& error);

    bool m_configured = false;
    std::string m_configError;
    Config m_config;
    AliasTable m_aliases;
    std::mutex m_storageMutex;    // Serializes CascLib reads of the open storage.
    std::mutex m_openMutex;       // Guards m_storage, m_opening and m_openError.
    std::condition_variable m_opened;
    bool m_opening = false;
    std::string m_openError;
    void* m_storage = nullptr;    // Set once; read without m_openMutex only after OpenStorage succeeded.
    StorageOpener m_openStorage;
    VerifiedEntries m_verified;
    MemoryCache m_memory { MEMORY_CACHE_CAP, MEMORY_ENTRY_LIMIT };
    std::mutex m_keptMutex;       // Guards Exists's read, kept for the open that follows.
    std::string m_keptName;
    std::vector<uint8_t> m_keptBytes;
    mutable std::mutex m_iconMutex;   // Guards the icon queue, the icon in flight and m_iconStopping.
    std::condition_variable m_iconWake;
    std::deque<uint32_t> m_iconQueue;
    uint32_t m_iconInFlight = 0;
    bool m_iconStopping = false;
    std::once_flag m_iconWorkerStarted;
    std::thread m_iconWorker;
    mutable std::shared_mutex m_dependencyMutex;
    std::map<std::string, Dependency> m_dependencies;
    std::once_flag m_fallbacksRead;
    AnimationFallbacks m_fallbacks;
    bool m_hasFallbacks = false;
    std::once_flag m_displayTablesRead;
    ModelSkins m_skins;
    bool m_hasSkins = false;
    RetailDisplays m_displays;
    bool m_hasDisplays = false;
    RetailItemDisplays m_itemDisplays;
    bool m_hasItemDisplays = false;
    Db2Table m_itemAppearances;   // Kept from the item tables for the browser index, which joins it too.
    bool m_hasItemAppearances = false;
    std::function<void(const std::string&)> m_warn;
    StockReader m_readStock;
    std::once_flag m_npcTablesRead;
    RetailNpcTables m_npcTables;
    bool m_hasNpcTables = false;
    std::mutex m_bodyMutex;
    std::map<uint32_t, std::unique_ptr<BodySlot>> m_bodies;   // Slots never move: matches hold them unlocked.
    std::atomic<bool> m_displayTablesLoaded { false };
    std::atomic<bool> m_npcTablesLoaded { false };
    std::mutex m_prefetchMutex;
    std::condition_variable m_prefetchWake;
    PrefetchSchedule m_prefetchSchedule;
    std::map<uint32_t, StockBody> m_prefetchStock;   // By race * 2 + sex, until the worker matches it.
    bool m_prefetchStop = false;
    std::thread m_prefetchWorker;
    std::once_flag m_raceTablesRead;
    RetailRaces m_races;
    bool m_hasRaces = false;
    std::once_flag m_playerTablesRead;
    RetailPlayerOptions m_playerOptions;
    RetailPlayerRequirements m_playerRequirements;
    RetailSkinLayouts m_skinLayouts;
    bool m_hasPlayerTables = false;
    std::once_flag m_guildTabardsRead;
    RetailGuildTabards m_guildTabards;
    bool m_hasGuildTabards = false;
    // Checked by whichever thread comes first; the other waits for it.
    struct PlayerBodyCheck {
        std::once_flag checked;
        bool draws = false;
        std::string error;
    };
    // Composed under its own lock, so a thread that wants a skin another is composing waits for that one.
    struct PlayerSkin {
        std::mutex composing;
        bool composed = false;
        std::vector<uint8_t> bytes;
    };
    // Read under its own lock, as a skin is composed. One already read is not held again for a list of players: the
    // client has it loaded.
    struct PlayerModel {
        std::mutex reading;
        bool read = false;
        std::shared_ptr<ConvertedModel> held;
    };
    std::mutex m_playerMutex;   // Guards the three maps, whose entries never move, not the entries.
    std::map<uint32_t, PlayerBodyCheck> m_playerBodies;   // By race * 2 + sex.
    std::map<std::string, PlayerSkin> m_playerSkins;      // By PlayerSkinName.
    std::map<uint32_t, PlayerModel> m_playerModels;       // By FileDataID.
    std::atomic<bool> m_holdsPlayerModels { false };      // Between a list of players and the empty one that ends it.
    std::mutex m_playerPrefetchMutex;   // Guards the queue and the flags.
    std::condition_variable m_playerPrefetchWake;
    std::deque<PlayerAhead> m_playerQueue;
    bool m_playersListed = false;   // The queue is a new list, whose models are to be kept.
    bool m_playersDrop = false;
    bool m_playerPrefetchStop = false;
    std::thread m_playerPrefetchWorker;
    std::mutex m_geosetMutex;
    std::map<uint32_t, std::vector<uint32_t>> m_modelGeosets;
    std::mutex m_fitMutex;
    std::map<uint32_t, HelmFit> m_fits;
    CacheBudget m_convertedBudget;
    CacheBudget m_decodedBudget;
    std::once_flag m_preloadStarted;
    std::vector<std::thread> m_preloads;
    std::once_flag m_browserStarted;
    std::thread m_browserWorker;
    std::atomic<IndexState> m_browserState { IndexState::Idle };
    RetailIndex m_browserIndex;   // Written by the worker before the state turns Ready, then read only.
    std::string m_browserError;   // Written by the worker before the state turns Failed.
};

}

#endif
