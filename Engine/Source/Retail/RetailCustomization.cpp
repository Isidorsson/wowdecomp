#include "Engine/Source/Retail/RetailCustomization.h"
#include <algorithm>

namespace Retail {

// Physical columns of the layouts (WoWDBDefs).
constexpr size_t CHOICE_OPTION = 2;
constexpr size_t CHOICE_REQUIREMENT = 3;
constexpr size_t CHOICE_ORDER = 5;
constexpr size_t ELEMENT_CHOICE = 0;
constexpr size_t ELEMENT_RELATED = 1;
constexpr size_t ELEMENT_GEOSET = 2;
constexpr size_t ELEMENT_MATERIAL = 4;
constexpr size_t GEOSET_TYPE = 0;
constexpr size_t GEOSET_ID = 1;
constexpr size_t MATERIAL_TARGET = 0;
constexpr size_t MATERIAL_RESOURCE = 1;
constexpr size_t TEXTURE_USAGE = 1;
constexpr size_t TEXTURE_MATERIAL = 2;

constexpr uint32_t BAKE_USAGE = 0;
// ChrModelTextureLayer: target 10 is texture type 6, the hair, on every player-race layout.
constexpr uint32_t HAIR_TARGET = 10;

template <typename Value>
static Value Find(const std::map<uint32_t, Value>& map, uint32_t key, Value fallback = {}) {
    auto found = map.find(key);
    return found == map.end() ? fallback : found->second;
}

// The lowest usage-0 file of each material resource.
static std::map<uint32_t, uint32_t> FilesByMaterial(const Db2Table& textureFiles) {
    std::map<uint32_t, uint32_t> files;
    for (size_t row = 0; row < textureFiles.RowCount(); row++) {
        if (textureFiles.Value(row, TEXTURE_USAGE) != BAKE_USAGE) {
            continue;
        }
        uint32_t& file = files[textureFiles.Value(row, TEXTURE_MATERIAL)];
        uint32_t id = textureFiles.RowId(row);
        file = file ? std::min(file, id) : id;
    }
    return files;
}

void CustomizationIndex::Build(const CustomizationTables& tables) {
    this->m_files = FilesByMaterial(tables.textureFiles);
    this->m_order.clear();
    this->m_requirements.clear();
    this->m_choices.clear();
    for (size_t row = 0; row < tables.choices.RowCount(); row++) {
        uint32_t choice = tables.choices.RowId(row);
        uint32_t order = tables.choices.Value(row, CHOICE_ORDER);
        this->m_order[choice] = order;
        this->m_requirements[choice] = tables.choices.Value(row, CHOICE_REQUIREMENT);
        this->m_choices[tables.choices.Value(row, CHOICE_OPTION)].emplace(order, choice);
    }

    std::map<uint32_t, CustomizationGeoset> geosets;
    for (size_t row = 0; row < tables.geosets.RowCount(); row++) {
        geosets[tables.geosets.RowId(row)] = { tables.geosets.Value(row, GEOSET_TYPE), tables.geosets.Value(row, GEOSET_ID) };
    }
    std::map<uint32_t, std::pair<uint32_t, uint32_t>> materials;   // Id to (target, resource).
    for (size_t row = 0; row < tables.materials.RowCount(); row++) {
        materials[tables.materials.RowId(row)] = { tables.materials.Value(row, MATERIAL_TARGET), tables.materials.Value(row, MATERIAL_RESOURCE) };
    }

    this->m_elements.clear();
    for (size_t row = 0; row < tables.elements.RowCount(); row++) {
        Element element;
        element.related = tables.elements.Value(row, ELEMENT_RELATED);
        auto geoset = geosets.find(tables.elements.Value(row, ELEMENT_GEOSET));
        if (geoset != geosets.end()) {
            element.hasGeoset = true;
            element.geoset = geoset->second;
        }
        auto material = materials.find(tables.elements.Value(row, ELEMENT_MATERIAL));
        if (material != materials.end()) {
            element.hasMaterial = true;
            element.target = material->second.first;
            element.file = Find(this->m_files, material->second.second, 0u);
        }
        this->m_elements[tables.elements.Value(row, ELEMENT_CHOICE)].push_back(element);
    }
}

NpcLook CustomizationIndex::LookOf(const std::set<uint32_t>& chosen) const {
    NpcLook look;
    for (uint32_t choice : chosen) {
        auto elements = this->m_elements.find(choice);
        if (elements == this->m_elements.end()) {
            continue;
        }
        for (const Element& element : elements->second) {
            if (element.related && !chosen.count(element.related)) {
                continue;
            }
            if (element.hasGeoset) {
                look.geosets.push_back(element.geoset);
            }
            if (element.file) {
                look.materials.push_back({ element.target, element.file });
            }
            if (element.hasMaterial && element.target == HAIR_TARGET) {
                look.hasHairColor = true;
                look.hairColorOrder = Find(this->m_order, choice, 0u);
                look.hairTexture = element.file;
            }
        }
    }
    return look;
}

std::vector<uint32_t> CustomizationIndex::ChoicesOf(uint32_t option) const {
    std::vector<uint32_t> ordered;
    auto choices = this->m_choices.find(option);
    if (choices != this->m_choices.end()) {
        for (const auto& [order, choice] : choices->second) {
            ordered.push_back(choice);
        }
    }
    return ordered;
}

uint32_t CustomizationIndex::RequirementOf(uint32_t choice) const {
    return Find(this->m_requirements, choice, 0u);
}

uint32_t CustomizationIndex::FileOf(uint32_t resource) const {
    return Find(this->m_files, resource, 0u);
}

}
