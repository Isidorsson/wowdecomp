#include "Engine/Source/Retail/RetailGuildTabards.h"

namespace Retail {

// Physical columns (WoWDBDefs); each table's last field is its relation.
constexpr size_t BACKGROUND_TIER = 0;
constexpr size_t BACKGROUND_SECTION = 1;
constexpr size_t BACKGROUND_FILE = 2;
constexpr size_t BORDER_STYLE = 0;
constexpr size_t BORDER_TIER = 1;
constexpr size_t BORDER_SECTION = 2;
constexpr size_t BORDER_FILE = 3;
constexpr size_t EMBLEM_SECTION = 0;
constexpr size_t EMBLEM_COLOR = 1;
constexpr size_t EMBLEM_FILE = 2;

constexpr uint32_t CLASSIC_TIER = 0;

bool RetailGuildTabards::Load(const Db2Table& backgrounds, const Db2Table& borders, const Db2Table& emblems, std::string& error) {
    if (!KnownLayout(backgrounds, GUILD_TABARD_BACKGROUND_LAYOUT, "GuildTabardBackground", error)
        || !KnownLayout(borders, GUILD_TABARD_BORDER_LAYOUT, "GuildTabardBorder", error)
        || !KnownLayout(emblems, GUILD_TABARD_EMBLEM_LAYOUT, "GuildTabardEmblem", error)) {
        return false;
    }

    for (size_t row = 0; row < backgrounds.RowCount(); row++) {
        if (backgrounds.Value(row, BACKGROUND_TIER) == CLASSIC_TIER) {
            this->m_backgrounds[{ backgrounds.Relation(row), backgrounds.Value(row, BACKGROUND_SECTION) }] = backgrounds.Value(row, BACKGROUND_FILE);
        }
    }
    for (size_t row = 0; row < borders.RowCount(); row++) {
        if (borders.Value(row, BORDER_TIER) == CLASSIC_TIER) {
            this->m_borders[{ borders.Value(row, BORDER_STYLE), borders.Relation(row), borders.Value(row, BORDER_SECTION) }] = borders.Value(row, BORDER_FILE);
        }
    }
    for (size_t row = 0; row < emblems.RowCount(); row++) {
        this->m_emblems[{ emblems.Relation(row), emblems.Value(row, EMBLEM_COLOR), emblems.Value(row, EMBLEM_SECTION) }] = emblems.Value(row, EMBLEM_FILE);
    }
    return true;
}

template <typename Key>
static uint32_t FileOf(const std::map<Key, uint32_t>& files, const Key& key) {
    auto found = files.find(key);
    return found == files.end() ? 0 : found->second;
}

GuildFiles RetailGuildTabards::Files(const GuildDesign& design) const {
    GuildFiles files = {};
    for (uint32_t section = 0; section < BODY_SECTIONS; section++) {
        files[section][GUILD_BACKGROUND] = FileOf(this->m_backgrounds, std::make_tuple(design.background, section));
        files[section][GUILD_BORDER] = FileOf(this->m_borders, std::make_tuple(design.border, design.borderColor, section));
        files[section][GUILD_EMBLEM] = FileOf(this->m_emblems, std::make_tuple(design.emblem, design.emblemColor, section));
    }
    return files;
}

}
