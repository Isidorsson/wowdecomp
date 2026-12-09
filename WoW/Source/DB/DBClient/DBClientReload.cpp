#include "WoW/Source/DB/DBClient/DBClientReload.h"

// The table list comes from WarcraftXL core; a build without it has nothing to reload.
#if defined(WOWDECOMP_DEV_REMOTE) && __has_include("wxl/core/client_dbs.def")

#include <atomic>
#include <cstdint>
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/Storm/H/storm.h"
#include "WoW/Source/DB/DBClient/DBClient.h"

static const uint32_t DBC_SIGNATURE = 'CBDW';
static const uint32_t DBC_HEADER_SIZE = 5 * sizeof(uint32_t);
// What WowClientDB_Common::Load opens a table with.
static const uint32_t DBC_OPEN_FLAGS = 0x20000;

static bool SameName(const char* asked, const char* file) {
    for (; *asked && *file; asked++, file++) {
        char a = *asked == '/' ? '\\' : *asked;
        char b = *file;
        a = static_cast<char>(a >= 'A' && a <= 'Z' ? a - 'A' + 'a' : a);
        b = static_cast<char>(b >= 'A' && b <= 'Z' ? b - 'A' + 'a' : b);

        if (a != b) {
            return false;
        }
    }

    return !*asked && !*file;
}

// Everything Load would stop the client on, checked first. The file is read whole so its length can be held to the header.
template <class T>
static bool Validate(const char* file, std::string& message) {
    SFileImpl* f = nullptr;

    if (!SFile::OpenEx(nullptr, file, DBC_OPEN_FLAGS, &f) || !f) {
        message = "cannot open it";
        return false;
    }

    uint32_t size = SFileGetFileSize(f, nullptr);
    uint32_t header[5] = {};
    bool read = size >= DBC_HEADER_SIZE && SFileReadFile(f, header, DBC_HEADER_SIZE, nullptr, nullptr, 0);
    SFileCloseFile(f);

    if (!read || header[0] != DBC_SIGNATURE) {
        message = "not a DBC file";
        return false;
    }

    uint32_t rows = header[1];
    uint32_t columns = header[2];
    uint32_t rowSize = header[3];
    uint32_t stringSize = header[4];

    if (!rows) {
        message = "has no rows; the client keeps a table with none unloaded, so it is left as it is";
        return false;
    }

    if (columns != static_cast<uint32_t>(T::s_numColumns) || rowSize != static_cast<uint32_t>(T::s_rowSize)) {
        message = "has " + std::to_string(columns) + " columns of " + std::to_string(rowSize) + " bytes a row, the client reads " +
            std::to_string(T::s_numColumns) + " of " + std::to_string(T::s_rowSize);
        return false;
    }

    uint64_t expected = DBC_HEADER_SIZE + static_cast<uint64_t>(rows) * rowSize + stringSize;

    if (expected != size) {
        message = "is " + std::to_string(size) + " bytes, its header says " + std::to_string(expected) + " (still being written?)";
        return false;
    }

    return true;
}

// Readers on other threads see either the old rows or the new ones: lookups find nothing while the pointers change,
// and the range opens again only once they all point at the new rows.
template <class Store>
static void Close(Store& db) {
    db.m_numRecords = 0;
    db.m_minID = 0xFFFFFFF;
    db.m_maxID = -1;
    std::atomic_thread_fence(std::memory_order_seq_cst);
}

template <class Store>
static void Open(Store& db, Store& fresh) {
    std::atomic_thread_fence(std::memory_order_seq_cst);
    db.m_maxID = fresh.m_maxID;
    db.m_minID = fresh.m_minID;
    db.m_numRecords = fresh.m_numRecords;
    db.m_loaded = 1;
    // fresh's rows are db's now: Reset forgets them without freeing, so its destructor leaves them alone.
    fresh.Reset();
}

template <class T>
static void Adopt(WowClientDB<T>& db, WowClientDB<T>& fresh) {
    Close(db);
    db.m_records = fresh.m_records;
    db.m_recordsById = fresh.m_recordsById;
    db.m_strings = fresh.m_strings;
    Open(db, fresh);
}

template <class T>
static void Adopt(WowClientDB_RLE<T>& db, WowClientDB_RLE<T>& fresh) {
    Close(db);
    db.m_data = fresh.m_data;
    db.m_records = fresh.m_records;
    db.m_recordsById = fresh.m_recordsById;
    db.m_strings = fresh.m_strings;
    Open(db, fresh);
}

template <template <class> class Store, class T>
static bool ReloadStore(Store<T>& db, const char* file, std::string& message) {
    if (!Validate<T>(file, message)) {
        return false;
    }

    int32_t before = db.m_numRecords;
    Store<T> fresh;
    fresh.Load(__FILE__, __LINE__);

    if (!fresh.m_loaded) {
        message = "read no rows";
        return false;
    }

    Adopt(db, fresh);
    message = std::to_string(db.m_numRecords) + " rows (was " + std::to_string(before) + "), ids " +
        std::to_string(db.m_minID) + ".." + std::to_string(db.m_maxID);
    return true;
}

// What ClientDBInitialize builds from a table after loading it.
static void RebuildDerived(const char* file) {
    if (SameName(file, "DBFilesClient\\GameTables.dbc")) {
        GameTablesInitialize();
    } else if (SameName(file, "DBFilesClient\\Resistances.dbc")) {
        InitResistances();
    } else if (SameName(file, "DBFilesClient\\TerrainType.dbc")) {
        InitTerrainTypeFlags();
    } else if (SameName(file, "DBFilesClient\\ItemSubClass.dbc") || SameName(file, "DBFilesClient\\ItemClass.dbc")) {
        InitWeaponSubclasses();
        SDBItemSubclassInitialize();
    } else if (SameName(file, "DBFilesClient\\Light.dbc")) {
        InitLights(true);
    }
}

bool ClientDbIsTable(const char* name) {
#define WXL_CLIENT_DB(global, Rec, store, file, row_size) \
    if (SameName(name, file)) {                           \
        return true;                                      \
    }
#include "wxl/core/client_dbs.def"
#undef WXL_CLIENT_DB
    return false;
}

bool ClientDbReload(const char* name, std::string& message) {
#define WXL_CLIENT_DB(global, Rec, store, file, row_size)  \
    if (SameName(name, file)) {                            \
        bool reloaded = ReloadStore(global, file, message); \
        if (reloaded) {                                    \
            RebuildDerived(file);                          \
        }                                                  \
        return reloaded;                                   \
    }
#include "wxl/core/client_dbs.def"
#undef WXL_CLIENT_DB
    message = "not a table the client loads";
    return false;
}

#else

bool ClientDbIsTable(const char* name) {
    return false;
}

bool ClientDbReload(const char* name, std::string& message) {
    return false;
}

#endif
