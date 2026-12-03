#include "Engine/Source/Retail/RetailPlayerLook.h"
#include <algorithm>

namespace Retail {

// Physical columns of the layout (WoWDBDefs): Name, ID (inline), SecondaryID, Flags, ChrModelID, OrderIndex, ...
constexpr size_t OPTION_CHR_MODEL = 4;
constexpr size_t OPTION_ORDER = 5;
// ChrCustomizationReq: ReqSource, ReqType, ClassMask, ...; ReqType bit 0 offers the choice at character creation.
constexpr size_t REQ_TYPE = 1;
constexpr size_t REQ_CLASS_MASK = 2;
constexpr uint32_t REQ_AT_CREATION = 0x1;
constexpr uint32_t LAST_CLASSIC_CLASS = 11;   // Druid.

struct ClassicBody {
    uint32_t race;
    uint32_t sex;
    uint32_t chrModel;
    LookOptions options;   // Skin Color, Face, Hair Style, Hair Color, then the fifth (ChrCustomizationOption, 12.1.5).
};

// Tauren pick horn style and horn colour for hair style and colour, as 3.3.5 labels them (ChrRaces HORNS).
static const ClassicBody CLASSIC_BODIES[] = {
    { 1, 0, 1, { 9, 10, 11, 12, 13 } },          // Human: Beard.
    { 1, 1, 2, { 14, 15, 16, 17, 501 } },        // Piercings.
    { 2, 0, 3, { 19, 20, 21, 22, 23 } },         // Orc: Beard.
    { 2, 1, 4, { 25, 26, 27, 28, 29 } },         // Piercings, as retail's Earrings.
    { 3, 0, 5, { 30, 31, 32, 33, 34 } },         // Dwarf: Beard.
    { 3, 1, 6, { 35, 36, 37, 38, 605 } },        // Piercings.
    { 4, 0, 7, { 40, 41, 42, 43, 44 } },         // Night Elf: Beard.
    { 4, 1, 8, { 49, 50, 51, 52, 53 } },         // Markings.
    { 5, 0, 9, { 58, 59, 60, 61, 62 } },         // Undead: Features, as retail's Jaw Features.
    { 5, 1, 10, { 63, 64, 65, 66, 67 } },        // Features, as retail's Jaw Features.
    { 6, 0, 11, { 68, 378, 71, 72, 73 } },       // Tauren: Facial Hair.
    { 6, 1, 12, { 74, 379, 77, 78, 79 } },       // Hair.
    { 7, 0, 13, { 80, 81, 82, 83, 84 } },        // Gnome: Beard.
    { 7, 1, 14, { 85, 86, 87, 88, 89 } },        // Earrings.
    { 8, 0, 15, { 90, 91, 92, 93, 94 } },        // Troll: Tusks.
    { 8, 1, 16, { 95, 96, 97, 98, 99 } },        // Tusks.
    { 10, 0, 19, { 110, 111, 112, 113, 114 } },  // Blood Elf: Facial Hair.
    { 10, 1, 20, { 119, 120, 121, 122, 123 } },  // Earrings.
    { 11, 0, 21, { 128, 129, 130, 131, 132 } },  // Draenei: Facial Hair.
    { 11, 1, 22, { 133, 134, 135, 136, 137 } },  // Horns.
};

bool LookOptionsOf(uint32_t chrModel, LookOptions& options) {
    for (const ClassicBody& body : CLASSIC_BODIES) {
        if (body.chrModel == chrModel) {
            options = body.options;
            return true;
        }
    }
    return false;
}

uint32_t ClassicChrModel(uint32_t race, uint32_t sex) {
    for (const ClassicBody& body : CLASSIC_BODIES) {
        if (body.race == race && body.sex == sex) {
            return body.chrModel;
        }
    }
    return 0;
}

bool RetailPlayerOptions::Load(const Db2Table& options, std::string& error) {
    if (!KnownLayout(options, CHR_CUSTOMIZATION_OPTION_LAYOUT, "ChrCustomizationOption", error)) {
        return false;
    }

    std::map<uint32_t, std::vector<std::pair<uint32_t, uint32_t>>> byModel;   // ChrModel to (order, option).
    for (size_t row = 0; row < options.RowCount(); row++) {
        byModel[options.Value(row, OPTION_CHR_MODEL)].push_back({ options.Value(row, OPTION_ORDER), options.RowId(row) });
    }
    this->m_options.clear();
    for (auto& [model, ordered] : byModel) {
        std::sort(ordered.begin(), ordered.end());
        std::vector<uint32_t>& ids = this->m_options[model];
        for (const auto& option : ordered) {
            ids.push_back(option.second);
        }
    }
    return true;
}

std::vector<uint32_t> RetailPlayerOptions::Options(uint32_t chrModel) const {
    auto found = this->m_options.find(chrModel);
    return found == this->m_options.end() ? std::vector<uint32_t>() : found->second;
}

bool RetailPlayerRequirements::Load(const Db2Table& requirements, std::string& error) {
    if (!KnownLayout(requirements, CHR_CUSTOMIZATION_REQ_LAYOUT, "ChrCustomizationReq", error)) {
        return false;
    }

    this->m_requirements.clear();
    for (size_t row = 0; row < requirements.RowCount(); row++) {
        this->m_requirements[requirements.RowId(row)] = { requirements.Value(row, REQ_TYPE), requirements.Value(row, REQ_CLASS_MASK) };
    }
    return true;
}

bool RetailPlayerRequirements::Allows(uint32_t requirement, uint32_t classId) const {
    if (!requirement) {
        return true;
    }
    auto found = this->m_requirements.find(requirement);
    if (found == this->m_requirements.end() || !(found->second.type & REQ_AT_CREATION)) {
        return false;
    }
    uint32_t mask = found->second.classMask;
    return !mask || (classId >= 1 && classId <= 32 && (mask & (1u << (classId - 1))));
}

std::vector<uint32_t> AllowedChoices(const CustomizationIndex& index, const RetailPlayerRequirements& requirements, uint32_t option, uint32_t classId) {
    std::vector<uint32_t> allowed;
    for (uint32_t choice : index.ChoicesOf(option)) {
        if (requirements.Allows(index.RequirementOf(choice), classId)) {
            allowed.push_back(choice);
        }
    }
    return allowed;
}

static uint32_t LookValue(const PlayerAppearance& appearance, uint32_t part) {
    const uint32_t values[LOOK_PARTS] = { appearance.skin, appearance.face, appearance.hairStyle, appearance.hairColor, appearance.facialHair };
    return values[part];
}

std::set<uint32_t> PlayerChoices(const CustomizationIndex& index, const RetailPlayerRequirements& requirements, const LookOptions& look,
    const std::vector<uint32_t>& options, const PlayerAppearance& appearance) {
    std::set<uint32_t> chosen;
    for (uint32_t option : options) {
        std::vector<uint32_t> allowed = AllowedChoices(index, requirements, option, appearance.classId);
        if (allowed.empty()) {
            continue;
        }
        auto part = std::find(look.begin(), look.end(), option);
        size_t at = part == look.end() ? 0 : std::min<size_t>(LookValue(appearance, static_cast<uint32_t>(part - look.begin())), allowed.size() - 1);
        chosen.insert(allowed[at]);
    }
    return chosen;
}

// A look value may pick any allowed choice of its option; every other option shows its first (PlayerChoices).
std::vector<uint32_t> PlayerTextureFiles(const CustomizationIndex& index, const RetailPlayerRequirements& requirements, const LookOptions& look,
    const std::vector<uint32_t>& options) {
    std::set<uint32_t> choices;
    for (uint32_t classId = 1; classId <= LAST_CLASSIC_CLASS; classId++) {
        for (uint32_t option : options) {
            std::vector<uint32_t> allowed = AllowedChoices(index, requirements, option, classId);
            bool picked = std::find(look.begin(), look.end(), option) != look.end();
            choices.insert(allowed.begin(), picked || allowed.empty() ? allowed.end() : allowed.begin() + 1);
        }
    }

    std::set<uint32_t> files;
    for (const ChosenMaterial& material : index.LookOf(choices).materials) {
        files.insert(material.file);
    }
    return { files.begin(), files.end() };
}

}
