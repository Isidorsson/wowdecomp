#include "DevStream.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include <windows.h>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <map>
#include <vector>
#include "Engine/Source/Event/Event.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/Os/TimeManager.h"
#include "Engine/Source/lua-5.1/src/lauxlib.h"
#include "Engine/Source/lua-5.1/src/lua.h"
#include "WoW/Common/TextureCache.h"
#include "WoW/Source/DB/DBClient/DBCacheRefresh.h"
#include "WoW/Source/DB/DBClient/DBClientReload.h"
#include "WoW/Source/DevRemoteLog.h"
#include "WoW/Source/DevStreamArchives.h"
#include "WoW/Source/DevStreamPath.h"
#include "WoW/Source/DevStreamReload.h"
#include "WoW/Source/DevStreamScripts.h"
#include "WoW/Source/DevStreamSpinner.h"
#include "WoW/Source/DevStreamWatch.h"

// A file is handled once it has gone this long without another change, and a batch waits until every waiting file
// has: a converter writes a model, its skins and its textures one after another, and they belong in one batch.
static const uint32_t QUIET_MS = 300;

// Past this, files that are due are handled even though others still change or are held open (a file written
// without pause): it is counted from when the longest waiting due file became due.
static const uint32_t BATCH_HOLD_MAX_MS = 5000;

// How often a file still held open by its writer is looked at again before it is given up on (about 15 s).
static const uint32_t SETTLE_TRIES = 50;

static const uint32_t SCAN_INTERVAL_MS = 2000;
static const size_t RECENT_LINES = 40;

// When a watch overflows, the files changed this recently under its root are taken as changed.
static const auto OVERFLOW_WINDOW = std::chrono::seconds(30);

// Tables terrain chunks build their ground clutter from when they load: a reload loads the map around the player again.
static const char* const CLUTTER_TABLES[] = {
    "DBFilesClient\\GroundEffectDoodad.dbc", "DBFilesClient\\GroundEffectTexture.dbc",
};

// Tables whose rows decide how units look: a reload makes every unit and player in view again.
static const char* const DISPLAY_TABLES[] = {
    "DBFilesClient\\CreatureDisplayInfo.dbc", "DBFilesClient\\CreatureDisplayInfoExtra.dbc", "DBFilesClient\\CreatureModelData.dbc",
    "DBFilesClient\\ItemDisplayInfo.dbc", "DBFilesClient\\CharSections.dbc", "DBFilesClient\\CharHairGeosets.dbc",
    "DBFilesClient\\CharacterFacialHairStyles.dbc", "DBFilesClient\\HelmetGeosetVisData.dbc", "DBFilesClient\\ChrRaces.dbc",
};

enum class Kind { Texture, Model, Interface, Table, World, Sound, Other };

struct Root {
    std::string path;    // absolute, trailing backslash
    std::string prefix;  // put before a path under it to give the client's name
    bool archive;        // a folder archive, so a higher archive can hide its files
    DevStreamFolder folder;
    bool scripts = false;  // the server's script folder: its files go to the server, the client loads none
};

struct Pending {
    Root root;
    std::string relative;
    bool removed;
    uint32_t due;
    uint32_t tries;
};

// What one round of changes asks for once all its files are handled.
struct Batch {
    bool reloadUi = false;
    bool world = false;
    bool portraits = false;  // a unit or a texture it may draw with changed
    DevStreamRedraw redraw;
    std::vector<std::string> scripts;  // saved server scripts, relative to the script folder
};

static bool s_enabled = true;
static bool s_chat = true;
static bool s_patchesChanged = true;
static uint32_t s_nextScan;
static std::vector<Root> s_roots;
static std::vector<std::string> s_patchDirectories;
static std::map<std::string, Pending> s_pending;
static std::deque<std::string> s_recent;

static const char* KindName(Kind kind) {
    switch (kind) {
        case Kind::Texture: return "texture";
        case Kind::Model: return "model";
        case Kind::Interface: return "interface";
        case Kind::Table: return "table";
        case Kind::World: return "world";
        case Kind::Sound: return "sound";
        default: return "other";
    }
}

static Kind Classify(const std::string& name) {
    std::string extension = DevStreamExtension(name);

    if (extension == "blp") return Kind::Texture;
    if (extension == "m2" || extension == "mdx" || extension == "mdl" || extension == "skin" || extension == "anim") return Kind::Model;
    if (extension == "lua" || extension == "xml" || extension == "toc") return Kind::Interface;
    if (extension == "dbc" && ClientDbIsTable(name.c_str())) return Kind::Table;
    if (extension == "adt" || extension == "wmo" || extension == "wdt" || extension == "wdl") return Kind::World;
    if (extension == "wav" || extension == "mp3" || extension == "ogg") return Kind::Sound;
    return Kind::Other;
}

static bool IsClutterTable(const std::string& name) {
    for (const char* table : CLUTTER_TABLES) {
        if (DevStreamPathKey(name) == DevStreamPathKey(table)) {
            return true;
        }
    }

    return false;
}

static bool IsDisplayTable(const std::string& name) {
    for (const char* table : DISPLAY_TABLES) {
        if (DevStreamPathKey(name) == DevStreamPathKey(table)) {
            return true;
        }
    }

    return false;
}

// Runs fn(L) with a guard on the stack; nothing happens before Lua exists.
template <class Fn>
static void WithLua(Fn fn) {
    lua_State* L = FrameScript_GetContext();

    if (!L) {
        return;
    }

    int32_t top = lua_gettop(L);
    fn(L);
    lua_settop(L, top);
}

static void Echo(const std::string& line) {
    WithLua([&](lua_State* L) {
        lua_getglobal(L, "DEFAULT_CHAT_FRAME");

        if (!lua_istable(L, -1)) {
            return;
        }

        lua_getfield(L, -1, "AddMessage");

        if (!lua_isfunction(L, -1)) {
            return;
        }

        std::string text = "|cff66ccff[stream]|r " + line;
        lua_pushvalue(L, -2);
        lua_pushstring(L, text.c_str());
        lua_pcall(L, 2, 0, 0);
    });
}

static void Log(const std::string& line) {
    DevRemoteLogAppend("stream", line.c_str());
    s_recent.push_back(line);

    if (s_recent.size() > RECENT_LINES) {
        s_recent.pop_front();
    }

    if (s_chat) {
        Echo(line);
    }
}

static void CallHook(Kind kind, const std::string& name, const std::string& message) {
    WithLua([&](lua_State* L) {
        lua_getglobal(L, "DevStream_OnReload");

        if (!lua_isfunction(L, -1)) {
            return;
        }

        lua_pushstring(L, KindName(kind));
        lua_pushstring(L, name.c_str());
        lua_pushstring(L, message.c_str());
        lua_pcall(L, 3, 0, 0);
    });
}

static std::string ApplyModel(const std::string& name, bool removed, Batch& batch) {
    if (!DevStreamIsModelName(name)) {
        return "not a model file name the client loads";
    }

    uint32_t dropped = DevStreamEvictModel(name, batch.redraw.evicted);

    if (!dropped) {
        if (removed || !DevStreamInWorld()) {
            return "not loaded, the next use reads it";
        }

        // Not cached may mean it was missing: whatever drew a placeholder for it is made again from the new file.
        batch.redraw.added.push_back(name);
        return "not loaded, what in view uses it is made again";
    }

    // Doodads hold their models through the map: loading the map again makes them from the file.
    batch.world = batch.world || DevStreamInWorld();
    return std::to_string(dropped) + " cached model file(s) dropped";
}

static std::string ApplyTable(const std::string& name, Batch& batch) {
    std::string message;

    if (!ClientDbReload(name.c_str(), message)) {
        return message;
    }

    batch.redraw.everyUnit = batch.redraw.everyUnit || IsDisplayTable(name);
    batch.world = batch.world || (IsClutterTable(name) && DevStreamInWorld());
    return message;
}

static std::string ApplyWorld(const std::string& name, Batch& batch) {
    if (!DevStreamInWorld()) {
        return "not in the world, read when the map loads";
    }

    batch.world = true;
    return DevStreamReadAreaInfo(name) ? "tile list read again, map reloading" : "map reloading";
}

// Handles one file and says what it did; what the batch needs once (a map load, ReloadUI) is left to Finish.
static std::string ApplyTexture(const std::string& name, Batch& batch) {
    uint32_t busy = 0;
    uint32_t atlas = 0;
    uint32_t reloaded = DevStreamReloadTexture(name, busy, atlas);
    batch.portraits = batch.portraits || reloaded > 0;
    std::string message = std::to_string(reloaded) + " texture(s) read again";
    message += busy ? ", " + std::to_string(busy) + " still loading" : "";
    message += atlas ? ", " + std::to_string(atlas) + " in the UI atlas changed size or format, not read again (a ReloadUI takes them)" : "";

    // A character's skin, hair and armor pieces are pasted into one texture per character from their own cache:
    // read again there, the characters in view are made again to paste them anew.
    uint32_t pieces = 0;
    uint32_t refused = 0;
    TextureCacheReloadFile(name.c_str(), pieces, refused);
    batch.redraw.everyUnit = batch.redraw.everyUnit || pieces > 0;
    message += pieces ? ", " + std::to_string(pieces) + " character texture(s) read again" : "";
    message += refused ? ", " + std::to_string(refused) + " character texture(s) still loading or changed size or format, not read again (a relog takes them)" : "";
    return message;
}

static std::string Apply(const std::string& name, Kind kind, bool removed, Batch& batch) {
    switch (kind) {
        case Kind::Texture:
            return ApplyTexture(name, batch);

        case Kind::Model:
            return ApplyModel(name, removed, batch);

        case Kind::Interface:
            batch.reloadUi = true;
            return "interface reloading";

        case Kind::Table:
            return ApplyTable(name, batch);

        case Kind::World:
            return ApplyWorld(name, batch);

        case Kind::Sound: {
            uint32_t cached = 0;
            uint32_t dropped = DevStreamDropSound(name, cached);

            if (dropped) {
                return std::to_string(dropped) + " cached sound(s) dropped, the next play reads the file";
            }

            return "not among the " + std::to_string(cached) + " cached sound(s), the next play reads it";
        }

        default:
            return "no live reload for this kind of file";
    }
}

static void Finish(Batch& batch) {
    uint32_t clutter = DevStreamDropClutterModels(batch.redraw.evicted);

    if (clutter) {
        Log(std::to_string(clutter) + " ground clutter model(s) made again");
    }

    if (!batch.redraw.Empty()) {
        uint32_t redrawn = DevStreamRedrawObjects(batch.redraw);

        if (redrawn) {
            Log(std::to_string(redrawn) + " object(s) in view made again");
            batch.portraits = true;
        }
    }

    if (batch.portraits) {
        DevStreamRedrawPortraits();
    }

    if (!batch.redraw.added.empty() && !batch.world && DevStreamPlaceholderDoodads()) {
        Log("a doodad near the player draws the missing-model placeholder, loading the map again in case it is a new model");
        batch.world = true;
    }

    if (batch.world && DevStreamReloadWorld()) {
        Log("map around the player loaded again");
    }

    if (!batch.scripts.empty()) {
        Log(std::to_string(batch.scripts.size()) + " server script(s) saved, " + DevStreamSendServerScripts(batch.scripts));
    }

    // Last: ReloadUI throws away the Lua state the hooks above ran in.
    if (batch.reloadUi) {
        DevStreamReloadInterface();
    }
}

static std::string Handle(const std::string& name, bool removed, Batch& batch) {
    Kind kind = Classify(name);
    std::string message = Apply(name, kind, removed, batch);
    Log(name + ": " + message);
    CallHook(kind, name, message);
    return message;
}

// A file its writer still holds open would be read half written.
static bool Settled(const std::string& path) {
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    CloseHandle(file);
    return true;
}

static bool Exists(const std::string& path, bool* directory) {
    DWORD attributes = GetFileAttributesA(path.c_str());
    *directory = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
    return attributes != INVALID_FILE_ATTRIBUTES;
}

// False for a file that is not queued.
static bool Enqueue(const Root& root, const std::string& relative, bool removed, uint32_t now) {
    bool directory = false;
    Exists(root.path + relative, &directory);

    // Editor swap and temp files and the like are never handled on their own (stream reload still takes them by
    // name), and queued they would hold the batch of every real change next to them.
    bool handled = root.scripts ? DevStreamIsServerScript(relative) : Classify(root.prefix + relative) != Kind::Other;

    if (directory || !handled) {
        return false;
    }

    s_pending[DevStreamPathKey(root.prefix + relative)] = { root, relative, removed, now + QUIET_MS, 0 };
    return true;
}

// Every file under root, or only those written within window when it is non-zero.
static uint32_t EnqueueTree(const Root& root, std::chrono::seconds window, uint32_t now) {
    std::error_code error;
    auto since = std::filesystem::file_time_type::clock::now() - window;
    uint32_t queued = 0;
    std::filesystem::recursive_directory_iterator it(root.path, std::filesystem::directory_options::skip_permission_denied, error);

    for (; !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
        if (!it->is_regular_file(error) || (window.count() && it->last_write_time(error) < since)) {
            continue;
        }

        queued += Enqueue(root, DevStreamBackslashed(it->path().string().substr(root.path.size())), false, now) ? 1 : 0;
    }

    return queued;
}

static const Root* FindRoot(const std::string& path) {
    for (const Root& root : s_roots) {
        if (DevStreamPathKey(root.path) == DevStreamPathKey(path)) {
            return &root;
        }
    }

    return nullptr;
}

static void Rescan(uint32_t now) {
    std::vector<std::string> mounted = s_patchesChanged ? DevStreamMountNewPatches() : std::vector<std::string>();
    s_patchesChanged = false;
    s_roots.clear();

    for (const DevStreamFolder& folder : DevStreamListFolders()) {
        s_roots.push_back({ folder.root, "", true, folder });
    }

    std::string addons = DevStreamLooseRoot("Interface");

    if (!addons.empty()) {
        s_roots.push_back({ addons, "Interface\\", false, {} });
    }

    std::string scripts = DevStreamScriptsRoot();

    if (!scripts.empty()) {
        s_roots.push_back({ scripts, "Server scripts\\", false, {}, true });
    }

    for (const Root& root : s_roots) {
        DevStreamWatchAdd(root.path, true);
    }

    s_patchDirectories = DevStreamPatchDirectories();

    for (const std::string& directory : s_patchDirectories) {
        DevStreamWatchAdd(directory, false);
    }

    for (const std::string& path : mounted) {
        const Root* root = FindRoot(path);

        if (root) {
            uint32_t queued = EnqueueTree(*root, std::chrono::seconds(0), now);
            Log("opened new patch folder " + path + ", " + std::to_string(queued) + " file(s) to take in");
        } else {
            // A packed archive lists no file names, so what it replaces shows as each thing is loaded next.
            Log("opened new packed patch " + path + "; files already loaded stay until loaded again (stream world, stream ui)");
        }
    }
}

static bool IsPatchDirectory(const std::string& path) {
    for (const std::string& directory : s_patchDirectories) {
        if (DevStreamPathKey(directory) == DevStreamPathKey(path)) {
            return true;
        }
    }

    return false;
}

static void TakeChanges(uint32_t now) {
    std::vector<DevStreamChange> changes;
    DevStreamWatchTake(changes);

    for (const DevStreamChange& change : changes) {
        if (!s_enabled) {
            continue;
        }

        if (IsPatchDirectory(change.root)) {
            s_patchesChanged = true;
            s_nextScan = now;
            continue;
        }

        const Root* root = FindRoot(change.root);

        if (!root) {
            continue;
        }

        if (change.relative.empty()) {
            uint32_t queued = EnqueueTree(*root, OVERFLOW_WINDOW, now);
            Log("too many changes at once under " + root->path + ", taking the " + std::to_string(queued) + " written in the last 30 s");
            continue;
        }

        Enqueue(*root, change.relative, change.removed, now);
    }
}

static bool IsDue(const Pending& pending, uint32_t now) {
    return static_cast<int32_t>(now - pending.due) >= 0;
}

// A due file its writer still holds open waits another QUIET_MS, up to SETTLE_TRIES times. True if it waits.
static bool PutOffIfHeldOpen(Pending& pending, uint32_t now) {
    bool directory = false;
    std::string path = pending.root.path + pending.relative;

    if (!Exists(path, &directory) || Settled(path) || pending.tries + 1 >= SETTLE_TRIES) {
        return false;
    }

    pending.tries++;
    pending.due = now + QUIET_MS;
    return true;
}

// Whether the files that are due should wait for the rest of the round: some file is still changing or still held
// open, and the due files have not yet waited BATCH_HOLD_MAX_MS. Files are opened to look only when everything else is
// ready, so a hold does not open every due file each frame.
static bool HoldBatch(uint32_t now) {
    bool changing = false;
    uint32_t longest = 0;

    for (const auto& entry : s_pending) {
        const Pending& pending = entry.second;

        if (!IsDue(pending, now)) {
            changing = true;
        } else {
            uint32_t age = now - pending.due;
            longest = age > longest ? age : longest;
        }
    }

    if (longest >= BATCH_HOLD_MAX_MS) {
        return false;
    }

    if (changing) {
        return true;
    }

    bool heldOpen = false;

    for (auto& entry : s_pending) {
        heldOpen = PutOffIfHeldOpen(entry.second, now) || heldOpen;
    }

    return heldOpen;
}

// The due files that can be read, or that are gone; ones still being written wait.
static std::vector<Pending> TakeDue(uint32_t now) {
    std::vector<Pending> due;

    if (HoldBatch(now)) {
        return due;
    }

    for (auto it = s_pending.begin(); it != s_pending.end();) {
        Pending& pending = it->second;

        if (!IsDue(pending, now)) {
            ++it;
            continue;
        }

        bool directory = false;
        std::string path = pending.root.path + pending.relative;
        bool present = Exists(path, &directory);

        if (present && !Settled(path) && ++pending.tries < SETTLE_TRIES) {
            pending.due = now + QUIET_MS;
            ++it;
            continue;
        }

        if (present && pending.tries >= SETTLE_TRIES) {
            Log(pending.root.prefix + pending.relative + ": still held open by another program, skipped");
        } else {
            pending.removed = !present;
            due.push_back(pending);
        }

        it = s_pending.erase(it);
    }

    return due;
}

static void ProcessDue(uint32_t now) {
    std::vector<Pending> due = TakeDue(now);

    if (due.empty()) {
        return;
    }

    Batch batch;

    for (const Pending& pending : due) {
        std::string name = pending.root.prefix + pending.relative;

        if (pending.root.scripts) {
            batch.scripts.push_back(pending.relative);
            continue;
        }

        if (pending.root.archive && !pending.removed && DevStreamShadowed(pending.root.folder, name.c_str())) {
            Log(name + ": a higher archive serves this file, so the change does not show");
            continue;
        }

        Handle(name, pending.removed, batch);
    }

    Finish(batch);
    DevStreamSpinnerDone(static_cast<uint32_t>(due.size()));
}

static std::string ReloadNow(const std::string& name) {
    Batch batch;
    std::string message = Handle(DevStreamBackslashed(name), false, batch);
    Finish(batch);
    return message;
}

static std::string Status() {
    std::string out = std::string("streaming ") + (s_enabled ? "on" : "off") + ", chat " + (s_chat ? "on" : "off") + ", " +
        std::to_string(s_pending.size()) + " file(s) waiting\n";

    for (const Root& root : s_roots) {
        out += "watching " + root.path + (root.archive ? " (archive, priority " + std::to_string(root.folder.priority) + ")" : " (loose)") + "\n";
    }

    for (const std::string& line : s_recent) {
        out += "  " + line + "\n";
    }

    return out;
}

static std::string Refresh(const std::string& arguments) {
    size_t space = arguments.find(' ');
    std::string cache = arguments.substr(0, space);
    int32_t id = space == std::string::npos ? 0 : atoi(arguments.c_str() + space + 1);

    if (!DevStreamInWorld()) {
        return "error: not in the world\n";
    }

    std::string message;
    bool known = DBCacheRefresh(cache, id, message);
    Log(message);
    return (known ? "" : "error: ") + message + "\n";
}

static int32_t Script_DevStreamReload(lua_State* L) {
    std::string message = ReloadNow(luaL_checkstring(L, 1));
    lua_pushstring(L, message.c_str());
    return 1;
}

static int32_t Script_DevStreamRefresh(lua_State* L) {
    std::string arguments = std::string(luaL_checkstring(L, 1)) + " " + std::to_string(luaL_optinteger(L, 2, 0));
    std::string message = Refresh(arguments);
    lua_pushstring(L, message.c_str());
    return 1;
}

// Set by DevStreamReloadUI. ReloadUI from addon code that is not running for a click or key is refused as tainted;
// the streamer's next tick runs outside any script.
static bool s_reloadUiRequested = false;

static int32_t Script_DevStreamReloadUI(lua_State* L) {
    s_reloadUiRequested = true;
    return 0;
}

static int32_t Script_DevStreamStatus(lua_State* L) {
    lua_pushstring(L, Status().c_str());
    return 1;
}

// The Lua state is made again by every ReloadUI and on the way between glue and world, so the functions are put back
// whenever they are missing.
static void RegisterLua() {
    WithLua([](lua_State* L) {
        lua_getglobal(L, "DevStreamReload");

        if (!lua_isnil(L, -1)) {
            return;
        }

        lua_pushcfunction(L, Script_DevStreamReload);
        lua_setglobal(L, "DevStreamReload");
        lua_pushcfunction(L, Script_DevStreamRefresh);
        lua_setglobal(L, "DevStreamRefresh");
        lua_pushcfunction(L, Script_DevStreamStatus);
        lua_setglobal(L, "DevStreamStatus");
        lua_pushcfunction(L, Script_DevStreamReloadUI);
        lua_setglobal(L, "DevStreamReloadUI");
    });
}

static int32_t DevStreamPoll(const void* data, void* param) {
    uint32_t now = OsGetAsyncTimeMs();

    // Every frame: a ReloadUI makes a new Lua state, and AIO looks for DevStreamReloadUI when its addons first run.
    RegisterLua();

    if (static_cast<int32_t>(now - s_nextScan) >= 0) {
        s_nextScan = now + SCAN_INTERVAL_MS;
        Rescan(now);
    }

    TakeChanges(now);

    if (s_enabled) {
        ProcessDue(now);
    }

    DevStreamSpinnerWaiting(s_enabled ? static_cast<uint32_t>(s_pending.size()) : 0);

    if (s_reloadUiRequested) {
        s_reloadUiRequested = false;
        DevStreamReloadInterface();
    }

    return 1;
}

void DevStreamInitialize() {
    uint32_t now = OsGetAsyncTimeMs();
    s_nextScan = now;
    DevStreamScriptsInitialize();
    EventRegister(EVENT_ID_POLL, DevStreamPoll);
}

std::string DevStreamCommand(const std::string& payload) {
    size_t space = payload.find(' ');
    std::string command = payload.substr(0, space);
    std::string rest = space == std::string::npos ? "" : payload.substr(space + 1);

    if (command.empty() || command == "status") {
        return Status();
    } else if (command == "on" || command == "off") {
        s_enabled = command == "on";
        s_pending.clear();
        return "streaming " + command + "\n";
    } else if (command == "chat") {
        s_chat = rest != "off";
        return std::string("chat ") + (s_chat ? "on" : "off") + "\n";
    } else if (command == "reload" && !rest.empty()) {
        return ReloadNow(rest) + "\n";
    } else if (command == "world") {
        return DevStreamReloadWorld() ? "map around the player loaded again\n" : "error: not in the world\n";
    } else if (command == "ui") {
        DevStreamReloadInterface();
        return "interface reloading\n";
    } else if (command == "rescan") {
        s_patchesChanged = true;
        Rescan(OsGetAsyncTimeMs());
        return Status();
    } else if (command == "refresh" && !rest.empty()) {
        return Refresh(rest);
    }

    return "error: stream takes status, on, off, chat on|off, reload <path>, world, ui, rescan or refresh <cache> [id]\n";
}

#else

void DevStreamInitialize() {
}

std::string DevStreamCommand(const std::string& payload) {
    return "";
}

#endif
