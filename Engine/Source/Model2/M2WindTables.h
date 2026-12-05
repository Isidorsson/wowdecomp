// SPDX-License-Identifier: GPL-3.0-or-later
// Retail's wind rows and the one the wind blows by, ported from wxl-modern-m2 wind/Tables.hpp (dev d63e6d52). The rows
// are read from retail's WindSettings.db2, Weather.db2 and AreaTable.db2 (Engine/Source/Retail/WindTables.h); this
// part only keeps them and picks: the weather's row, else the area's (its own, else its parents', 8 levels at most),
// else the default row, else the built-in breeze (id 0). A row a table names but WindSettings lacks is skipped.
// Header-only: the converter's side (C++17) fills it, the client's wind reads it.

#ifndef ENGINE_SOURCE_MODEL2_M2WINDTABLES_H
#define ENGINE_SOURCE_MODEL2_M2WINDTABLES_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>

namespace M2Wind {

// Where the row in force came from.
enum class Source : uint32_t {
    Default = 0, // the default row, or the built-in breeze
    Area = 1,    // the area's AreaTable.WindSettingsID
    Weather = 2, // the weather's Weather.WindSettingsID
    Forced = 3,  // a fixed speed set by hand
};

// A WindSettings row (ModernM2::wind::Settings' fields).
struct WindRow {
    uint32_t id = 0;
    float baseDir[3] = {};
    float varianceDir[3] = {};
    float maxStepDir[3] = {};
    float baseMag = 0.0f;
    float varianceMagOver = 0.0f;
    float varianceMagUnder = 0.0f;
    float maxStepMag = 0.0f;
    float frequency = 0.0f;
    float duration = 0.0f;
    uint32_t flags = 0;
};

struct Choice {
    uint32_t row = 0; // a WindSettings id; 0: the built-in breeze
    Source source = Source::Default;
};

// The server's weather id while the client's weather shows an effect (type nonzero), else none.
inline uint32_t ShownWeather(uint32_t weatherId, uint32_t effectType) {
    return effectType ? weatherId : 0;
}

// The speed's factor: a weather that names no row of its own blows the area's (or the default) harder with its
// intensity (0 to 1).
inline float StormScale(Source source, float intensity, float gain) {
    if (source == Source::Weather) {
        return 1.0f;
    }
    return 1.0f + std::max(gain, 0.0f) * std::clamp(intensity, 0.0f, 1.0f);
}

class Tables {
    public:
    static constexpr int32_t MAX_AREA_DEPTH = 8;

    void AddRow(const WindRow& row) {
        this->m_rows[row.id] = row;
    }

    // A weather row's WindSettingsID (0: none, not kept).
    void AddWeather(uint32_t weatherId, uint32_t windSettingsId) {
        if (windSettingsId) {
            this->m_weatherWind[weatherId] = windSettingsId;
        }
    }

    // An area's WindSettingsID and parent (a row naming neither ends the walk, so is not kept).
    void AddArea(uint32_t areaId, uint32_t windSettingsId, uint32_t parentAreaId) {
        this->m_areaCount++;
        this->m_areasWithWind += windSettingsId ? 1 : 0;
        if (windSettingsId || parentAreaId) {
            this->m_areaWind[areaId] = { windSettingsId, parentAreaId };
        }
    }

    const WindRow* Row(uint32_t id) const {
        auto it = this->m_rows.find(id);
        return it == this->m_rows.end() ? nullptr : &it->second;
    }

    // The area's own row or its parents', 0 when none.
    uint32_t AreaRow(uint32_t areaId) const {
        for (int32_t depth = 0; areaId && depth < MAX_AREA_DEPTH; depth++) {
            auto it = this->m_areaWind.find(areaId);
            if (it == this->m_areaWind.end()) {
                return 0;
            }
            if (it->second.first) {
                return it->second.first;
            }
            areaId = it->second.second;
        }
        return 0;
    }

    // The row for a weather id (0: none) and an area (the subzone, else the zone).
    Choice Pick(uint32_t weatherId, uint32_t areaId, int32_t defaultRow) const {
        auto weather = this->m_weatherWind.find(weatherId);
        if (weatherId && weather != this->m_weatherWind.end() && this->Row(weather->second)) {
            return { weather->second, Source::Weather };
        }
        uint32_t area = this->AreaRow(areaId);
        if (area && this->Row(area)) {
            return { area, Source::Area };
        }
        if (defaultRow > 0 && this->Row(static_cast<uint32_t>(defaultRow))) {
            return { static_cast<uint32_t>(defaultRow), Source::Default };
        }
        return { 0, Source::Default };
    }

    size_t WindRows() const {
        return this->m_rows.size();
    }

    size_t WeathersWithWind() const {
        return this->m_weatherWind.size();
    }

    size_t Areas() const {
        return this->m_areaCount;
    }

    size_t AreasWithWind() const {
        return this->m_areasWithWind;
    }

    // Weather and area rows naming a WindSettings id the table lacks: about none when the columns are read right.
    size_t UnresolvedIds() const {
        size_t count = 0;
        for (const auto& [weather, wind] : this->m_weatherWind) {
            count += this->Row(wind) ? 0 : 1;
        }
        for (const auto& [area, windAndParent] : this->m_areaWind) {
            count += windAndParent.first && !this->Row(windAndParent.first) ? 1 : 0;
        }
        return count;
    }

    private:
    std::unordered_map<uint32_t, WindRow> m_rows;
    std::unordered_map<uint32_t, uint32_t> m_weatherWind;
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> m_areaWind; // id -> (WindSettingsID, ParentAreaID)
    size_t m_areaCount = 0;
    size_t m_areasWithWind = 0;
};

}

#endif
