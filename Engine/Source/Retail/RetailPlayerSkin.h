#ifndef ENGINE_SOURCE_RETAIL_RETAILPLAYERSKIN_H
#define ENGINE_SOURCE_RETAIL_RETAILPLAYERSKIN_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "Engine/Source/Retail/Db2Table.h"
#include "Engine/Source/Retail/RetailComposite.h"
#include "Engine/Source/Retail/RetailCustomization.h"
#include "Engine/Source/Retail/RetailGuildTabards.h"
#include "Engine/Source/Retail/RetailItemDisplays.h"
#include "Engine/Source/Retail/RetailPath.h"
#include "Engine/Source/Retail/RetailRaces.h"

namespace Retail {

// A retail body's skin texture (type 1) as retail composes it: its layout's size and sections
// (CharComponentTextureSections, ChrModelMaterial), and the chosen materials placed by the body's texture layers.

constexpr uint32_t CHAR_COMPONENT_TEXTURE_SECTIONS_FDID = 1360263;
constexpr uint32_t CHAR_COMPONENT_TEXTURE_SECTIONS_LAYOUT = 0x2173BA71;
constexpr uint32_t CHR_MODEL_MATERIAL_FDID = 3566562;
constexpr uint32_t CHR_MODEL_MATERIAL_LAYOUT = 0x22469480;

constexpr uint32_t SKIN_TEXTURE_TYPE = 1;
// A layer whose mask has every bit set covers the whole texture.
constexpr uint32_t WHOLE_TEXTURE_MASK = 0xFFFFFFFF;
// Players compose at half retail's size (1024x512 for the 2048x1024 bodies), about a quarter of the memory.
constexpr uint32_t PLAYER_SKIN_SHIFT = 1;
// The skin layers' garment targets (ChrModelTextureLayer): the underwear on the upper legs, and on females the bra on
// the upper torso.
constexpr uint32_t BOTTOM_GARMENT_TARGET = 13;
constexpr uint32_t TOP_GARMENT_TARGET = 14;

struct SkinSection {
    uint32_t type;
    CompositeRect rect;
};

struct SkinLayout {
    uint32_t width = 0;    // The skin texture's, from ChrModelMaterial.
    uint32_t height = 0;
    std::vector<SkinSection> sections;
};

class RetailSkinLayouts {
    public:
    bool Load(const Db2Table& sections, const Db2Table& materials, std::string& error);

    // Null for a layout without a skin size.
    const SkinLayout* Layout(uint32_t layoutId) const;

    private:
    std::map<uint32_t, SkinLayout> m_layouts;
};

struct PlannedLayer {
    uint32_t file;
    CompositeRect rect;
    uint32_t blend;

    bool operator==(const PlannedLayer& other) const { return file == other.file && rect == other.rect && blend == other.blend; }
};

// The skin's layers in layer order: per skin layer, each chosen material of its target, once per section its mask
// names (the whole texture for WHOLE_TEXTURE_MASK), with the rects scaled from the layout's size to width x height.
std::vector<PlannedLayer> PlanSkinLayers(const std::vector<TextureLayer>& layers, const SkinLayout& layout, const std::vector<ChosenMaterial>& materials,
    uint32_t width, uint32_t height);

// The worn slots (PLAYER_WORN_SLOTS) by name.
enum WornSlot : size_t { WORN_SHIRT, WORN_CHEST, WORN_BELT, WORN_PANTS, WORN_BOOTS, WORN_BRACERS, WORN_GLOVES, WORN_TABARD };
using WornDisplays = std::array<const RetailItemDisplay*, PLAYER_WORN_SLOTS>;   // Null for none.

// What a player wears on its skin: the items, and a guild design's files (null for none) in place of the tabard's.
struct WornOutfit {
    WornDisplays items = {};
    const GuildFiles* guild = nullptr;

    WornOutfit() = default;
    WornOutfit(const WornDisplays& worn) : items(worn) {}
};

// The worn items' body textures of a sex (0 male, 1 female) over the skin: per body section, the items in the classic
// layer order (CharacterComponent.cpp s_itemPriority, with UpdateItem's sleeve, cuff, robe and high boot rules), each
// alpha blended into the section's rects scaled to width x height. A texture the sex lacks is left out. A guild design
// fills the torso's layers 2 to 4 as ApplyGuildColor does, over the shirt and chest, in place of the tabard, under the
// belt.
std::vector<PlannedLayer> PlanWornLayers(const WornOutfit& outfit, uint32_t sex, const SkinLayout& layout, uint32_t width, uint32_t height);

// The chosen materials without the garments the outfit covers, by the classic rule (CharacterComponent.cpp
// CreateRequestTU and CreateRequestLU): the top goes under a shirt, chest or guild design on the upper torso, the
// bottom under pants or a robe on the upper legs. A belt or plain tabard over them leaves them on.
std::vector<ChosenMaterial> UncoveredMaterials(const std::vector<ChosenMaterial>& materials, const WornOutfit& outfit, uint32_t sex);

}

#endif
