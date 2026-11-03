#include "Engine/Source/Retail/RetailNpcDisplay.h"
#include <algorithm>
#include <map>
#include <set>
#include "Engine/Source/Retail/BodyMatch.h"
#include "Engine/Source/Retail/ItemTables.h"
#include "Engine/Source/Retail/RetailDisplays.h"
#include "Engine/Source/Retail/RetailPath.h"

namespace Retail {

// Physical columns of the layouts (WoWDBDefs).
constexpr size_t EXTRA_RACE = 1;
constexpr size_t EXTRA_SEX = 2;
constexpr size_t EXTRA_FLAGS = 4;
constexpr size_t EXTRA_SD_MATERIAL = 5;
constexpr size_t EXTRA_HD_MATERIAL = 6;
constexpr size_t ITEM_DISPLAY = 0;
constexpr size_t ITEM_SLOT = 1;
constexpr size_t OPTION_CHOICE = 1;

// Stock CreatureModelData ids of the bodies, male then female, races 1 to 21 (ChrRaces display ids; FACTS.md Q4).
// Goblin (9) is slice (b): its installed body is not a port of the retail goblin.
static const int32_t STOCK_BODIES[][2] = {
    { 49, 50 }, { 51, 52 }, { 53, 54 }, { 55, 56 }, { 57, 58 }, { 59, 60 }, { 182, 183 }, { 185, 186 }, { 0, 0 }, { 2208, 2209 },
    { 2248, 2250 }, { 2299, 2298 }, { 2353, 2354 }, { 2367, 2368 }, { 2369, 2370 }, { 2594, 2594 }, { 2604, 2604 }, { 2613, 2613 },
    { 2891, 2891 }, { 2940, 2940 }, { 2942, 2942 },
};
constexpr uint32_t STOCK_BODY_RACES = sizeof(STOCK_BODIES) / sizeof(STOCK_BODIES[0]);
constexpr uint32_t LAST_HD_PORT_RACE = 11;
constexpr uint32_t GOBLIN = 9;

uint32_t SyntheticExtraId(uint32_t retailExtraId) {
    return SYNTHETIC_EXTRA_ID_BASE + retailExtraId;
}

bool RetailExtraIdOf(uint32_t syntheticExtraId, uint32_t& retailExtraId) {
    if (syntheticExtraId < SYNTHETIC_EXTRA_ID_BASE) {
        return false;
    }
    retailExtraId = syntheticExtraId - SYNTHETIC_EXTRA_ID_BASE;
    return true;
}

int32_t StockBodyModelId(uint32_t race, uint32_t sex) {
    return race >= 1 && race <= STOCK_BODY_RACES && sex <= 1 ? STOCK_BODIES[race - 1][sex] : 0;
}

bool IsHdPortRace(uint32_t race) {
    return race >= 1 && race <= LAST_HD_PORT_RACE && race != GOBLIN;
}

static bool CheckLayouts(const NpcTables& tables, std::string& error) {
    return KnownLayout(tables.extra, CREATURE_DISPLAY_INFO_EXTRA_LAYOUT, "CreatureDisplayInfoExtra", error)
        && KnownLayout(tables.itemSlots, NPC_MODEL_ITEM_SLOT_DISPLAY_INFO_LAYOUT, "NPCModelItemSlotDisplayInfo", error)
        && KnownLayout(tables.options, CREATURE_DISPLAY_INFO_OPTION_LAYOUT, "CreatureDisplayInfoOption", error)
        && KnownLayout(tables.choices, CHR_CUSTOMIZATION_CHOICE_LAYOUT, "ChrCustomizationChoice", error)
        && KnownLayout(tables.elements, CHR_CUSTOMIZATION_ELEMENT_LAYOUT, "ChrCustomizationElement", error)
        && KnownLayout(tables.geosets, CHR_CUSTOMIZATION_GEOSET_LAYOUT, "ChrCustomizationGeoset", error)
        && KnownLayout(tables.materials, CHR_CUSTOMIZATION_MATERIAL_LAYOUT, "ChrCustomizationMaterial", error)
        && KnownLayout(tables.textureFiles, TEXTURE_FILE_DATA_LAYOUT, "TextureFileData", error);
}

template <typename Value>
static Value Find(const std::map<uint32_t, Value>& map, uint32_t key, Value fallback = {}) {
    auto found = map.find(key);
    return found == map.end() ? fallback : found->second;
}

static std::map<uint32_t, std::array<uint32_t, NPC_ITEM_SLOTS>> ItemsByExtra(const Db2Table& itemSlots) {
    std::map<uint32_t, std::array<uint32_t, NPC_ITEM_SLOTS>> items;
    for (size_t row = 0; row < itemSlots.RowCount(); row++) {
        uint32_t slot = itemSlots.Value(row, ITEM_SLOT);
        if (slot < NPC_ITEM_SLOTS) {
            items[itemSlots.Relation(row)][slot] = itemSlots.Value(row, ITEM_DISPLAY);
        }
    }
    return items;
}

static std::map<uint32_t, std::set<uint32_t>> ChoicesByExtra(const Db2Table& options) {
    std::map<uint32_t, std::set<uint32_t>> chosen;
    for (size_t row = 0; row < options.RowCount(); row++) {
        chosen[options.Relation(row)].insert(options.Value(row, OPTION_CHOICE));
    }
    return chosen;
}

bool RetailNpcTables::Load(const NpcTables& tables, std::string& error) {
    if (!CheckLayouts(tables, error)) {
        return false;
    }

    std::map<uint32_t, std::array<uint32_t, NPC_ITEM_SLOTS>> items = ItemsByExtra(tables.itemSlots);
    std::map<uint32_t, std::set<uint32_t>> chosen = ChoicesByExtra(tables.options);
    this->m_customization.Build({ tables.choices, tables.elements, tables.geosets, tables.materials, tables.textureFiles });
    const CustomizationIndex& index = this->m_customization;

    this->m_extras.clear();
    for (size_t row = 0; row < tables.extra.RowCount(); row++) {
        NpcExtra extra;
        extra.id = tables.extra.RowId(row);
        extra.race = tables.extra.Value(row, EXTRA_RACE);
        extra.sex = tables.extra.Value(row, EXTRA_SEX);
        extra.flags = tables.extra.Value(row, EXTRA_FLAGS);
        extra.sdBake = index.FileOf(tables.extra.Value(row, EXTRA_SD_MATERIAL));
        extra.hdBake = index.FileOf(tables.extra.Value(row, EXTRA_HD_MATERIAL));
        extra.items = Find(items, extra.id, std::array<uint32_t, NPC_ITEM_SLOTS>());
        auto choices = chosen.find(extra.id);
        if (choices != chosen.end()) {
            extra.look = index.LookOf(choices->second);
        }
        this->m_extras.push_back(std::move(extra));
    }
    std::sort(this->m_extras.begin(), this->m_extras.end(), [](const NpcExtra& a, const NpcExtra& b) { return a.id < b.id; });
    return true;
}

const NpcExtra* RetailNpcTables::Extra(uint32_t id) const {
    auto row = std::lower_bound(this->m_extras.begin(), this->m_extras.end(), id, [](const NpcExtra& r, uint32_t key) { return r.id < key; });
    return row != this->m_extras.end() && row->id == id ? &*row : nullptr;
}

bool BuildNpcPlan(const NpcExtra& extra, const BodyFits& bodyFits, NpcPlan& plan, std::string& reason) {
    plan = NpcPlan();
    plan.race = extra.race;
    plan.bodyModelId = StockBodyModelId(extra.race, extra.sex);
    if (!plan.bodyModelId) {
        reason = "race " + std::to_string(extra.race) + " has no installed body yet (slice b)";
        return false;
    }

    if (IsHdPortRace(extra.race) && extra.hdBake) {
        if (!bodyFits(extra.race, extra.sex)) {
            reason = "the installed body of race " + std::to_string(extra.race) + " is not the HD port its HD bake needs (slice b)";
            return false;
        }
        plan.bake = BakeUse::Warp;
        plan.bakeFile = extra.hdBake;
        plan.bakeName = WarpedBakeName(extra.hdBake, extra.race, extra.sex);
        return true;
    }

    if (!extra.sdBake) {
        reason = "no bake";
        return false;
    }
    plan.bake = BakeUse::AsIs;
    plan.bakeFile = extra.sdBake;
    plan.bakeName = RetailFileName(extra.sdBake) + ".blp";
    return true;
}

constexpr uint32_t FIRST_RETAIL_RACE = 22;

bool IsRetailBodyRace(uint32_t race) {
    return race == GOBLIN || race >= FIRST_RETAIL_RACE;
}

// Their bakes are SD only: the layout of their own model, the same body squares as the HD bakes of the ports.
bool BuildRetailRacePlan(const NpcExtra& extra, const NpcBody& body, const BodyFits& bodyFits, NpcPlan& plan, std::string& reason) {
    plan = NpcPlan();
    uint32_t bake = extra.hdBake ? extra.hdBake : extra.sdBake;
    if (!body.fileDataId) {
        reason = "race " + std::to_string(extra.race) + ": the display has no retail model";
        return false;
    }
    if (!bake) {
        reason = "no bake";
        return false;
    }

    plan.bakeFile = bake;
    uint32_t portRace = HdPortRace(body.fileDataId, extra.sex);
    if (portRace && bodyFits(portRace, extra.sex)) {
        plan.race = portRace;
        plan.bodyModelId = StockBodyModelId(portRace, extra.sex);
        plan.bake = BakeUse::Warp;
        plan.bakeName = WarpedBakeName(bake, portRace, extra.sex);
        return true;
    }

    plan.race = extra.race;
    plan.retailBody = true;
    plan.bodyModelId = static_cast<int32_t>(SyntheticNpcBodyModelId(body.retailModelId));
    plan.bake = BakeUse::AsIs;
    plan.bakeName = NpcBakeName(bake, extra.id);
    return true;
}

// An HD bake needs the installed body to be the HD port; a classic body cannot take it, so the NPC is drawn on its own
// retail body with the bake as is, as goblins and the newer races are.
static bool NeedsRetailBody(const NpcExtra& extra, const NpcBody& body, const BodyFits& bodyFits) {
    return IsHdPortRace(extra.race) && extra.hdBake && body.fileDataId && !bodyFits(extra.race, extra.sex);
}

bool PlanNpc(const NpcExtra& extra, const NpcBody& body, const BodyFits& bodyFits, NpcPlan& plan, std::string& reason) {
    if (IsRetailBodyRace(extra.race) || NeedsRetailBody(extra, body, bodyFits)) {
        return BuildRetailRacePlan(extra, body, bodyFits, plan, reason);
    }
    return BuildNpcPlan(extra, bodyFits, plan, reason);
}

}
