#include "Engine/Source/Retail/RetailPlayerSkin.h"
#include <algorithm>
#include <iterator>

namespace Retail {

// Physical columns of the layouts (WoWDBDefs).
constexpr size_t SECTION_LAYOUT = 0;
constexpr size_t SECTION_TYPE = 1;
constexpr size_t SECTION_X = 2;
constexpr size_t SECTION_Y = 3;
constexpr size_t SECTION_WIDTH = 4;
constexpr size_t SECTION_HEIGHT = 5;
constexpr size_t MATERIAL_LAYOUT = 1;
constexpr size_t MATERIAL_TYPE = 2;
constexpr size_t MATERIAL_WIDTH = 3;
constexpr size_t MATERIAL_HEIGHT = 4;

constexpr uint32_t SECTION_MASK_BITS = 32;

bool RetailSkinLayouts::Load(const Db2Table& sections, const Db2Table& materials, std::string& error) {
    if (!KnownLayout(sections, CHAR_COMPONENT_TEXTURE_SECTIONS_LAYOUT, "CharComponentTextureSections", error)
        || !KnownLayout(materials, CHR_MODEL_MATERIAL_LAYOUT, "ChrModelMaterial", error)) {
        return false;
    }

    std::map<uint32_t, SkinLayout> layouts;
    for (size_t row = 0; row < materials.RowCount(); row++) {
        if (materials.Value(row, MATERIAL_TYPE) == SKIN_TEXTURE_TYPE) {
            SkinLayout& layout = layouts[materials.Value(row, MATERIAL_LAYOUT)];
            layout.width = materials.Value(row, MATERIAL_WIDTH);
            layout.height = materials.Value(row, MATERIAL_HEIGHT);
        }
    }
    for (size_t row = 0; row < sections.RowCount(); row++) {
        auto layout = layouts.find(sections.Value(row, SECTION_LAYOUT));
        if (layout != layouts.end()) {
            layout->second.sections.push_back({ sections.Value(row, SECTION_TYPE), { sections.Value(row, SECTION_X), sections.Value(row, SECTION_Y),
                sections.Value(row, SECTION_WIDTH), sections.Value(row, SECTION_HEIGHT) } });
        }
    }
    for (auto& [id, layout] : layouts) {
        std::stable_sort(layout.sections.begin(), layout.sections.end(), [](const SkinSection& a, const SkinSection& b) { return a.type < b.type; });
    }
    this->m_layouts = std::move(layouts);
    return true;
}

const SkinLayout* RetailSkinLayouts::Layout(uint32_t layoutId) const {
    auto found = this->m_layouts.find(layoutId);
    return found == this->m_layouts.end() || !found->second.width || !found->second.height ? nullptr : &found->second;
}

static CompositeRect Scaled(const CompositeRect& rect, const SkinLayout& layout, uint32_t width, uint32_t height) {
    auto scale = [](uint32_t value, uint32_t to, uint32_t from) { return static_cast<uint32_t>(uint64_t(value) * to / from); };
    return { scale(rect.x, width, layout.width), scale(rect.y, height, layout.height), scale(rect.width, width, layout.width),
        scale(rect.height, height, layout.height) };
}

// The rects a layer's mask covers, as the layout has them.
static std::vector<CompositeRect> MaskRects(uint32_t mask, const SkinLayout& layout) {
    if (mask == WHOLE_TEXTURE_MASK) {
        return { { 0, 0, layout.width, layout.height } };
    }
    std::vector<CompositeRect> rects;
    for (const SkinSection& section : layout.sections) {
        if (section.type < SECTION_MASK_BITS && (mask & (1u << section.type))) {
            rects.push_back(section.rect);
        }
    }
    return rects;
}

std::vector<PlannedLayer> PlanSkinLayers(const std::vector<TextureLayer>& layers, const SkinLayout& layout, const std::vector<ChosenMaterial>& materials,
    uint32_t width, uint32_t height) {
    std::vector<PlannedLayer> planned;
    if (!layout.width || !layout.height) {
        return planned;
    }

    std::vector<TextureLayer> skin;
    std::copy_if(layers.begin(), layers.end(), std::back_inserter(skin), [](const TextureLayer& layer) { return layer.type == SKIN_TEXTURE_TYPE; });
    std::stable_sort(skin.begin(), skin.end(), [](const TextureLayer& a, const TextureLayer& b) { return a.layer < b.layer; });
    for (const TextureLayer& layer : skin) {
        for (const ChosenMaterial& material : materials) {
            if (material.target != layer.target) {
                continue;
            }
            for (const CompositeRect& rect : MaskRects(layer.sectionMask, layout)) {
                planned.push_back({ material.file, Scaled(rect, layout, width, height), layer.blend });
            }
        }
    }
    return planned;
}

// s_itemPriority's rows of the worn slots over the body sections; -1 for a section the slot does not paint.
constexpr int32_t NO_LAYER = -1;
constexpr size_t WORN_LAYERS = 7;
static const int32_t WORN_PRIORITY[PLAYER_WORN_SLOTS][BODY_SECTIONS] = {
    { 0, 0, -1, 0, 0, -1, -1, -1 },     // Shirt.
    { 1, 1, -1, 1, 1, 1, 1, -1 },       // Chest.
    { -1, -1, -1, -1, 5, 2, -1, -1 },   // Belt.
    { -1, -1, -1, -1, -1, 0, 0, -1 },   // Pants.
    { -1, -1, -1, -1, -1, -1, 2, 0 },   // Boots.
    { -1, 2, -1, -1, -1, -1, -1, -1 },  // Bracers.
    { -1, 3, 0, -1, -1, -1, -1, -1 },   // Gloves.
    { -1, -1, -1, 4, 4, -1, -1, -1 },   // Tabard.
};
constexpr size_t ARM_LOWER_SECTION = 1;
constexpr size_t TORSO_UPPER_SECTION = 3;
constexpr size_t TORSO_LOWER_SECTION = 4;
constexpr size_t LEG_UPPER_SECTION = 5;
constexpr size_t LEG_LOWER_SECTION = 6;
constexpr size_t FIRST_GUILD_LAYER = 2;
// The layers that cover a garment (CreateRequestTU's mask 0x7, CreateRequestLU's 0x3); what lies above them does not.
constexpr size_t TOP_COVERING_LAYERS = 3;
constexpr size_t BOTTOM_COVERING_LAYERS = 2;
// ItemDisplayInfo's geoset groups: sleeves, cuffs and high boots in the first; a robe and flared trousers in the third.
constexpr size_t FIRST_GEOSET_GROUP = 0;
constexpr size_t ROBE_GEOSET_GROUP = 2;

static bool HasGroup(const RetailItemDisplay* display, size_t group) {
    return display && display->geosetGroups[group];
}

// UpdateItem's layer of a slot's item in a section.
static int32_t WornLayer(const WornDisplays& worn, size_t slot, size_t section) {
    const RetailItemDisplay* item = worn[slot];
    if (section == ARM_LOWER_SECTION && HasGroup(item, FIRST_GEOSET_GROUP)) {
        return slot == WORN_CHEST ? 5 : slot == WORN_GLOVES ? 6 : WORN_PRIORITY[slot][section];
    }
    if (section != LEG_LOWER_SECTION) {
        return WORN_PRIORITY[slot][section];
    }
    if ((slot == WORN_CHEST || slot == WORN_PANTS) && HasGroup(item, ROBE_GEOSET_GROUP)) {
        return slot == WORN_PANTS && HasGroup(worn[WORN_CHEST], ROBE_GEOSET_GROUP) ? 3 : 4;
    }
    return slot == WORN_BOOTS && HasGroup(item, FIRST_GEOSET_GROUP) ? 3 : WORN_PRIORITY[slot][section];
}

static uint32_t SexFile(const BodyTexture& texture, uint32_t sex) {
    return sex ? texture.female : texture.male;
}

using WornSectionFiles = std::array<uint32_t, WORN_LAYERS>;

// What paints a section, by layer, 0 for none. As the classic slots do, a later slot on the same layer takes it.
static WornSectionFiles FilesOfSection(const WornOutfit& outfit, uint32_t sex, size_t section) {
    const WornDisplays& worn = outfit.items;
    WornSectionFiles files = {};
    for (size_t slot = 0; slot < PLAYER_WORN_SLOTS; slot++) {
        int32_t layer = worn[slot] ? WornLayer(worn, slot, section) : NO_LAYER;
        uint32_t file = layer == NO_LAYER ? 0 : SexFile(worn[slot]->body[section], sex);
        if (file) {
            files[static_cast<size_t>(layer)] = file;
        }
    }
    if (outfit.guild && (section == TORSO_UPPER_SECTION || section == TORSO_LOWER_SECTION)) {
        std::copy((*outfit.guild)[section].begin(), (*outfit.guild)[section].end(), files.begin() + FIRST_GUILD_LAYER);
    }
    return files;
}

static bool IsCovered(const WornOutfit& outfit, uint32_t sex, size_t section, size_t coveringLayers) {
    WornSectionFiles files = FilesOfSection(outfit, sex, section);
    return std::any_of(files.begin(), files.begin() + coveringLayers, [](uint32_t file) { return file != 0; });
}

std::vector<ChosenMaterial> UncoveredMaterials(const std::vector<ChosenMaterial>& materials, const WornOutfit& outfit, uint32_t sex) {
    bool topCovered = IsCovered(outfit, sex, TORSO_UPPER_SECTION, TOP_COVERING_LAYERS);
    bool bottomCovered = IsCovered(outfit, sex, LEG_UPPER_SECTION, BOTTOM_COVERING_LAYERS);
    std::vector<ChosenMaterial> uncovered;
    std::copy_if(materials.begin(), materials.end(), std::back_inserter(uncovered), [&](const ChosenMaterial& material) {
        return !(material.target == TOP_GARMENT_TARGET && topCovered) && !(material.target == BOTTOM_GARMENT_TARGET && bottomCovered);
    });
    return uncovered;
}

std::vector<PlannedLayer> PlanWornLayers(const WornOutfit& outfit, uint32_t sex, const SkinLayout& layout, uint32_t width, uint32_t height) {
    std::vector<PlannedLayer> planned;
    if (!layout.width || !layout.height) {
        return planned;
    }
    for (size_t section = 0; section < BODY_SECTIONS; section++) {
        for (uint32_t file : FilesOfSection(outfit, sex, section)) {
            for (const SkinSection& skinSection : layout.sections) {
                if (file && skinSection.type == section) {
                    planned.push_back({ file, Scaled(skinSection.rect, layout, width, height), BLEND_ALPHA });
                }
            }
        }
    }
    return planned;
}

}
