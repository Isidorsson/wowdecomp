#ifndef ENGINE_SOURCE_RETAIL_RETAILPLAYERLOOK_H
#define ENGINE_SOURCE_RETAIL_RETAILPLAYERLOOK_H

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "Engine/Source/Retail/Db2Table.h"
#include "Engine/Source/Retail/RetailCustomization.h"
#include "Engine/Source/Retail/RetailPath.h"

namespace Retail {

// A player's look on a retail body, in retail's terms: per customization option of the body's ChrModel, the choice
// the player's 3.3.5 appearance names. Each of the five 3.3.5 look values counts through the choices of one retail
// option that its class may pick at character creation.

constexpr uint32_t CHR_CUSTOMIZATION_OPTION_FDID = 3384247;
constexpr uint32_t CHR_CUSTOMIZATION_OPTION_LAYOUT = 0xDCC2A86E;
constexpr uint32_t CHR_CUSTOMIZATION_REQ_FDID = 3450453;
constexpr uint32_t CHR_CUSTOMIZATION_REQ_LAYOUT = 0xCA154412;

// The 3.3.5 look values, in PlayerAppearance's order.
enum LookPart : uint32_t { LOOK_SKIN, LOOK_FACE, LOOK_HAIR_STYLE, LOOK_HAIR_COLOR, LOOK_FACIAL_HAIR, LOOK_PARTS };

using LookOptions = std::array<uint32_t, LOOK_PARTS>;   // The retail option each value picks from, 0 for none.

// The options a ChrModel's look values pick from, fixed per model so a saved value keeps its meaning whatever order
// later retail builds list options in. False for a ChrModel without a table. The fifth value is the option 3.3.5's
// ChrRaces label names for the race and sex (beard, piercings, earrings, markings, tusks, horns, hair, features).
bool LookOptionsOf(uint32_t chrModel, LookOptions& options);

// The retail ChrModel of a classic race (1 to 8, 10 and 11) and sex (0 male, 1 female); 0 for any other.
uint32_t ClassicChrModel(uint32_t race, uint32_t sex);

// ChrCustomizationOption: each ChrModel's options, by OrderIndex.
class RetailPlayerOptions {
    public:
    bool Load(const Db2Table& options, std::string& error);

    // Empty for a ChrModel without options.
    std::vector<uint32_t> Options(uint32_t chrModel) const;

    private:
    std::map<uint32_t, std::vector<uint32_t>> m_options;   // ChrModel to option ids, by OrderIndex.
};

// ChrCustomizationReq: who may pick a choice that names a requirement.
class RetailPlayerRequirements {
    public:
    bool Load(const Db2Table& requirements, std::string& error);

    // Whether a class may pick a choice of requirement at character creation; a choice without one (0) is open to all.
    bool Allows(uint32_t requirement, uint32_t classId) const;

    private:
    struct Requirement {
        uint32_t type;
        uint32_t classMask;
    };

    std::map<uint32_t, Requirement> m_requirements;
};

// The choices of option a class may pick, by order index.
std::vector<uint32_t> AllowedChoices(const CustomizationIndex& index, const RetailPlayerRequirements& requirements, uint32_t option, uint32_t classId);

// The choices of a player of appearance on a body with options: a look value picks its option's allowed choice at
// that position (the last past them), every other option its first allowed choice.
std::set<uint32_t> PlayerChoices(const CustomizationIndex& index, const RetailPlayerRequirements& requirements, const LookOptions& look,
    const std::vector<uint32_t>& options, const PlayerAppearance& appearance);

// Every texture file a player of any class may show on a body with options, each once, ascending.
std::vector<uint32_t> PlayerTextureFiles(const CustomizationIndex& index, const RetailPlayerRequirements& requirements, const LookOptions& look,
    const std::vector<uint32_t>& options);

}

#endif
