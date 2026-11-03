#ifndef ENGINE_SOURCE_RETAIL_RETAILGUILDTABARDS_H
#define ENGINE_SOURCE_RETAIL_RETAILGUILDTABARDS_H

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include "Engine/Source/Retail/Db2Table.h"
#include "Engine/Source/Retail/RetailItemDisplays.h"
#include "Engine/Source/Retail/RetailPath.h"

namespace Retail {

// A guild tabard design on a retail body's skin. 3.3.5 pastes Background_<bg>, Border_<style>_<colour> and
// Emblem_<emblem>_<colour> per torso section (CCharacterComponent::ApplyGuildColor); retail lists the same files
// (tier 0, its later tiers are newer art) in GuildTabardBackground, GuildTabardBorder and GuildTabardEmblem, by section
// as the body sections number them (3 torso upper, 4 torso lower).

constexpr uint32_t GUILD_TABARD_BACKGROUND_FDID = 2909769;
constexpr uint32_t GUILD_TABARD_BACKGROUND_LAYOUT = 0xFA17E913;
constexpr uint32_t GUILD_TABARD_BORDER_FDID = 2920485;
constexpr uint32_t GUILD_TABARD_BORDER_LAYOUT = 0x4A8DDE7F;
constexpr uint32_t GUILD_TABARD_EMBLEM_FDID = 2910470;
constexpr uint32_t GUILD_TABARD_EMBLEM_LAYOUT = 0x9A3366EF;

// The layers of a design in drawing order, as ApplyGuildColor fills a torso section's layers 2, 3 and 4.
enum GuildLayer : size_t { GUILD_BACKGROUND, GUILD_BORDER, GUILD_EMBLEM, GUILD_LAYERS };
using GuildFiles = std::array<std::array<uint32_t, GUILD_LAYERS>, BODY_SECTIONS>;   // Per section, 0 for none.

class RetailGuildTabards {
    public:
    bool Load(const Db2Table& backgrounds, const Db2Table& borders, const Db2Table& emblems, std::string& error);

    GuildFiles Files(const GuildDesign& design) const;

    private:
    std::map<std::tuple<uint32_t, uint32_t>, uint32_t> m_backgrounds;              // Colour, section.
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, uint32_t> m_borders;        // Style, colour, section.
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, uint32_t> m_emblems;        // Emblem, colour, section.
};

}

#endif
