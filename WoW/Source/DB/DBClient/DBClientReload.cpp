#include "WoW/Source/DB/DBClient/DBClientReload.h"

// The table list comes from WarcraftXL core; a build without it has nothing to reload.
#if defined(WOWDECOMP_DEV_REMOTE) && __has_include("wxl/core/client_dbs.def")

#include <atomic>
#include <cstdint>
#include <cstring>
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/Storm/H/storm.h"
#include "WoW/Common/ComponentCore/CharacterComponent.h"
#include "WoW/Common/ComponentCore/ComponentUtils.h"
#include "WoW/Source/DB/DBClient/DBClient.h"
#include "WoW/Source/DB/RetailRaceRecords.h"
#include "WoW/Source/Ui/SpellBookFrame.h"
#include "WoW/Source/WorldClient/CDetailDoodadData.h"
#include "WoW/Source/WorldClient/DetailDoodad.h"
#include "WoW/Source/WorldClient/Map.h"

// SpellBookFrame.cpp.
extern TSBitField<TSFixedArray<uint32_t> > s_knownSpellBits;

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

// Grows array to count, the new elements zeroed (SetCount leaves them unset). Never shrinks.
template <class T>
static void GrowZeroed(TSFixedArray<T>& array, uint32_t count) {
    uint32_t before = array.m_count;

    if (count <= before) {
        return;
    }

    array.SetCount(count);
    memset(array.m_data + before, 0, sizeof(T) * (count - before));
}

// The known-spell bits and the language spells are sized from the tables' highest ids at world entry
// (CGSpellBook::InitializeGame) and indexed without a check, so a spell or language past the old highest id would be
// written past their end when the server teaches it. Spells already known keep their bits.
static void GrowSpellBook() {
    uint32_t spells = static_cast<uint32_t>(g_spellDB.m_maxID) + 1;

    if (spells > s_knownSpellBits.m_count) {
        GrowZeroed(s_knownSpellBits.m_bits, ((spells - 1) >> 5) + 1);
        s_knownSpellBits.m_count = spells;
    }

    GrowZeroed(CGSpellBook::m_languageSpells, static_cast<uint32_t>(g_languagesDB.m_maxID) + 1);
}

// How long the ground clutter list must be: past the highest doodad row, and past every doodad id a texture row names,
// since the two tables reload one at a time and a row may name a doodad that is not there (yet).
static uint32_t GroundClutterCount() {
    int32_t highest = g_groundEffectDoodadDB.m_maxID;

    for (int32_t i = 0; i < g_groundEffectTextureDB.m_numRecords; i++) {
        const GroundEffectTextureRec& rec = g_groundEffectTextureDB.m_records[i];

        for (int32_t id : rec.m_doodadID) {
            highest = id > highest ? id : highest;
        }
    }

    return static_cast<uint32_t>(highest < 0 ? 0 : highest) + 1;
}

// The ground clutter list (CDetailDoodad::Initialize) is sized from the highest doodad id and keeps row pointers and
// loaded models; terrain chunks index it with ids read live from GroundEffectTexture, without a check. It is built again
// from the new rows, long enough for every id those name; one with no row stays null, which draws no clutter. The
// chunks' clutter goes first: it reads the list's models on every fill.
static void RebuildGroundClutter() {
    CMap::ClearChunkDetailDoodads();
    CDetailDoodad::DestroyModels();

    uint32_t count = GroundClutterCount();
    CDetailDoodad::s_doodadList.SetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        GroundEffectDoodadRec* record = g_groundEffectDoodadDB.GetRecord(i);
        CDetailDoodadData* data = nullptr;

        if (record) {
            data = new (__FILE__, __LINE__) CDetailDoodadData();
            data->m_record = record;
        }

        CDetailDoodad::s_doodadList[i] = data;
    }
}

// One past the highest race * 2 + sex slot the rows fill.
template <class Rec>
static uint32_t SlotsFilled(const WowClientDB<Rec>& db) {
    uint32_t slots = 0;

    for (int32_t i = 0; i < db.m_numRecords; i++) {
        const Rec& rec = db.m_records[i];

        // The builders write such a row out of bounds at startup too: not taken as a reason to grow.
        if (rec.m_raceID < 0 || rec.m_sexID < 0) {
            continue;
        }

        uint32_t slot = static_cast<uint32_t>(rec.m_raceID) * 2 + static_cast<uint32_t>(rec.m_sexID) + 1;
        slots = slot > slots ? slot : slots;
    }

    return slots;
}

// The skin, face and hair lookup and the facial hair counts (CCharacterComponent::Initialize) are indexed by race * 2 +
// sex, sized for the races at startup and filled without a check; the lookup also keeps pointers into the old rows.
// Both are built anew, long enough for the new rows and races, and swapped in, the length last so a reader never
// indexes past either. The old ones are kept, as the old rows are: the component thread may be compositing from them.
static void RebuildCharLookups() {
    if (g_charSectionsDB.m_numRecords <= 0) {
        return;
    }

    uint32_t length = CCharacterComponent::s_chrVarArrayLength;
    uint32_t needed[] = { 2 * ChrRaceCapacity() + 2, SlotsFilled(g_charSectionsDB), SlotsFilled(g_characterFacialHairStylesDB) };

    for (uint32_t n : needed) {
        length = n > length ? n : length;
    }

    st_race* lookup = nullptr;
    uint32_t* counts = nullptr;

    if (!BuildComponentArray(length, &lookup) || !lookup || !CountFacialFeatures(length, &counts) || !counts) {
        return;
    }

    CCharacterComponent::s_chrVarArray = lookup;
    CCharacterComponent::s_characterFacialHairStylesList = counts;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    CCharacterComponent::s_chrVarArrayLength = length;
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
    } else if (SameName(file, "DBFilesClient\\Spell.dbc") || SameName(file, "DBFilesClient\\Languages.dbc")) {
        GrowSpellBook();
    } else if (SameName(file, "DBFilesClient\\GroundEffectDoodad.dbc") || SameName(file, "DBFilesClient\\GroundEffectTexture.dbc")) {
        RebuildGroundClutter();
    } else if (SameName(file, "DBFilesClient\\CharSections.dbc") || SameName(file, "DBFilesClient\\CharacterFacialHairStyles.dbc") ||
               SameName(file, "DBFilesClient\\ChrRaces.dbc")) {
        RebuildCharLookups();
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
