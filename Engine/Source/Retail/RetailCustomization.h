#ifndef ENGINE_SOURCE_RETAIL_RETAILCUSTOMIZATION_H
#define ENGINE_SOURCE_RETAIL_RETAILCUSTOMIZATION_H

#include <cstdint>
#include <map>
#include <set>
#include <vector>
#include "Engine/Source/Retail/Db2Table.h"

namespace Retail {

// What retail customization choices show, indexed once for NPC Extra rows (RetailNpcDisplay.h) and players
// (RetailPlayerLook.h) alike: per choice its elements, each a geoset and a material, maybe only with another choice.

struct CustomizationTables {
    const Db2Table& choices;        // ChrCustomizationChoice: option and order index.
    const Db2Table& elements;       // ChrCustomizationElement: what a choice shows, maybe only with another choice.
    const Db2Table& geosets;        // ChrCustomizationGeoset.
    const Db2Table& materials;      // ChrCustomizationMaterial: texture target and material resource.
    const Db2Table& textureFiles;   // TextureFileData: material resource to file.
};

// A geoset a choice shows: retail GeosetType (0 hair, 1 beard, 2 sideburns, 3 moustache, 24 tauren horns) and id.
struct CustomizationGeoset {
    uint32_t type;
    uint32_t id;

    bool operator==(const CustomizationGeoset& other) const { return type == other.type && id == other.id; }
};

// A chosen material: its ChrModelTextureTarget and file, which a retail body places by its texture layers.
struct ChosenMaterial {
    uint32_t target;
    uint32_t file;

    bool operator==(const ChosenMaterial& other) const { return target == other.target && file == other.file; }
};

// What a set of customization choices shows that a 3.3.5 character can: geosets, materials and the hair colour.
struct NpcLook {
    std::vector<CustomizationGeoset> geosets;
    std::vector<ChosenMaterial> materials;   // Every chosen material with a file.
    bool hasHairColor = false;
    uint32_t hairColorOrder = 0;   // The Hair Color choice's order index, which is the installed colour index.
    uint32_t hairTexture = 0;      // Its texture (target 10), for the log.
};

class CustomizationIndex {
    public:
    void Build(const CustomizationTables& tables);

    // What the chosen choices show: an element counts when it needs no other choice or its other choice is chosen too.
    NpcLook LookOf(const std::set<uint32_t>& chosen) const;
    // The choices of option by order index.
    std::vector<uint32_t> ChoicesOf(uint32_t option) const;
    // The ChrCustomizationReq a choice names, 0 for none.
    uint32_t RequirementOf(uint32_t choice) const;
    // A material resource's file: its lowest usage-0 TextureFileData row, 0 for none.
    uint32_t FileOf(uint32_t resource) const;

    private:
    struct Element {
        uint32_t related = 0;
        bool hasGeoset = false;
        CustomizationGeoset geoset = {};
        bool hasMaterial = false;
        uint32_t target = 0;
        uint32_t file = 0;
    };

    std::map<uint32_t, uint32_t> m_order;                          // Choice to order index.
    std::map<uint32_t, uint32_t> m_requirements;                   // Choice to ChrCustomizationReq.
    std::map<uint32_t, std::map<uint32_t, uint32_t>> m_choices;    // Option to order index to choice.
    std::map<uint32_t, std::vector<Element>> m_elements;           // Choice to its elements, in row order.
    std::map<uint32_t, uint32_t> m_files;                          // Material resource to file.
};

}

#endif
