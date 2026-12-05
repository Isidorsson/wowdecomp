// SPDX-License-Identifier: GPL-3.0-or-later
// The wind (M2Wind.h), ported from wxl-modern-m2 wind/Wind.cpp (dev d63e6d52): retail's row for the weather and the
// area walked by the field, published under a sequence lock (one writer, readers anywhere).

#include "Engine/Source/Model2/M2Wind.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Model2/ModernM2/wind/Field.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <future>
#include <stdexcept>
#include <string>

namespace M2Wind {

namespace {

constexpr const char* LOG_FILE = "Logs/M2Physics.log";
constexpr float DEGREES = 0.0174532925f;

// What the frame publishes.
struct State {
    uint32_t row = 0;       // the WindSettings row in force (0: the built-in breeze)
    Source source = Source::Default;
    float time = 0.0f;      // seconds since the field started: a clock for phases
    float direction[3] = {}; // unit, where the air goes
    float speed = 0.0f;     // now, gusts included
    float gustWave = 0.0f;
    float gustWavelength = 1.0f;
};

Config s_config;
std::atomic<bool> s_on { true };
ModernM2::wind::Field s_field;

// Main thread only.
TableLoader s_loader;
std::future<std::shared_ptr<const Tables>> s_loading;
std::string s_loadError;
std::shared_ptr<const Tables> s_tables;
uint32_t s_weatherId = 0;
WeatherReader s_weatherReader = nullptr;
uint32_t s_areaId = 0;
uint32_t s_lastRow = UINT32_MAX;
Source s_lastSource = Source::Forced;

std::atomic<uint32_t> s_seq { 0 };
State s_state;
std::atomic<bool> s_ready { false };

uint32_t s_samples = 0;
double s_sumSpeed = 0.0;
float s_minSpeed = 1e9f;
float s_maxSpeed = 0.0f;
std::chrono::steady_clock::time_point s_lastLine = std::chrono::steady_clock::now();

void Write(const State& s) {
    s_seq.fetch_add(1, std::memory_order_acq_rel);
    std::atomic_thread_fence(std::memory_order_release);
    std::memcpy(&s_state, &s, sizeof(s));
    s_seq.fetch_add(1, std::memory_order_release);
    s_ready.store(true, std::memory_order_release);
}

bool Read(State& out) {
    if (!s_ready.load(std::memory_order_acquire)) {
        return false;
    }
    for (;;) {
        uint32_t before = s_seq.load(std::memory_order_acquire);
        if (before & 1) {
            continue;
        }
        std::memcpy(&out, &s_state, sizeof(out));
        std::atomic_thread_fence(std::memory_order_acquire);
        if (s_seq.load(std::memory_order_relaxed) == before) {
            return true;
        }
    }
}

const char* SourceName(Source source) {
    switch (source) {
        case Source::Weather:
            return "the weather's";
        case Source::Area:
            return "the area's";
        case Source::Forced:
            return "a fixed speed";
        default:
            return "the default";
    }
}

ModernM2::wind::Settings SettingsOf(const WindRow& row) {
    ModernM2::wind::Settings settings;
    settings.id = row.id;
    for (int32_t k = 0; k < 3; k++) {
        settings.baseDir[k] = row.baseDir[k];
        settings.varianceDir[k] = row.varianceDir[k];
        settings.maxStepDir[k] = row.maxStepDir[k];
    }
    settings.baseMag = row.baseMag;
    settings.varianceMagOver = row.varianceMagOver;
    settings.varianceMagUnder = row.varianceMagUnder;
    settings.maxStepMag = row.maxStepMag;
    settings.frequency = row.frequency;
    settings.duration = row.duration;
    settings.flags = row.flags;
    return settings;
}

// The tables' load started at the first frame, and taken once it is done.
void PollTables() {
    if (s_loader && !s_loading.valid() && !s_tables && s_loadError.empty()) {
        s_loading = std::async(std::launch::async, [loader = s_loader] {
            std::string error;
            std::shared_ptr<const Tables> tables = loader(error);
            if (!tables) {
                throw std::runtime_error(error.empty() ? std::string("not read") : error);
            }
            return tables;
        });
        return;
    }
    if (!s_loading.valid() || s_loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        return;
    }
    try {
        s_tables = s_loading.get();
        Blizzard::Log::Printf(1, LOG_FILE, "wind: retail tables read: %zu wind rows, %zu weathers with a wind, %zu areas of which %zu with a wind, %zu ids naming no row\n",
            s_tables->WindRows(), s_tables->WeathersWithWind(), s_tables->Areas(), s_tables->AreasWithWind(), s_tables->UnresolvedIds());
    } catch (const std::exception& e) {
        s_loadError = e.what();
        Blizzard::Log::Printf(1, LOG_FILE, "wind: retail tables not read (%s): the built-in breeze blows everywhere\n", s_loadError.c_str());
    }
}

struct ClientWeather {
    uint32_t type = 0;
    float intensity = 0.0f;
};

ClientWeather ReadWeather() {
    ClientWeather weather;
    if (s_weatherReader && s_weatherReader(weather.type, weather.intensity)) {
        weather.intensity = weather.type ? std::clamp(weather.intensity, 0.0f, 1.0f) : 0.0f;
    } else {
        weather = {};
    }
    return weather;
}

// The row for the weather and the area, used by the field when it changes.
Choice UseRow(const ClientWeather& weather) {
    uint32_t weatherId = ShownWeather(s_weatherId, weather.type);
    Choice choice = s_tables ? s_tables->Pick(weatherId, s_areaId, s_config.defaultSettings) : Choice {};
    if (choice.row == s_lastRow && choice.source == s_lastSource) {
        return choice;
    }
    s_lastRow = choice.row;
    s_lastSource = choice.source;
    const WindRow* row = s_tables ? s_tables->Row(choice.row) : nullptr;
    s_field.Use(row ? SettingsOf(*row) : ModernM2::wind::Breeze());
    Blizzard::Log::Printf(1, LOG_FILE, "wind: row %u (%s%s), area %u, weather %u (type %u, intensity %.2f): base %g yd/s, gusts %g to %g\n",
        choice.row, SourceName(choice.source), row ? ", from WindSettings.db2" : ", the built-in breeze", s_areaId, weatherId, weather.type,
        weather.intensity, s_field.Row().baseMag * s_config.speedScale, s_field.Min() * s_config.speedScale, s_field.Max() * s_config.speedScale);
    return choice;
}

void TellMinute(const State& s) {
    s_sumSpeed += s.speed;
    s_minSpeed = std::min(s_minSpeed, s.speed);
    s_maxSpeed = std::max(s_maxSpeed, s.speed);
    s_samples++;
    auto now = std::chrono::steady_clock::now();
    if (now - s_lastLine < std::chrono::seconds(60)) {
        return;
    }
    s_lastLine = now;
    float heading = std::atan2(s.direction[1], s.direction[0]) / DEGREES;
    Blizzard::Log::Printf(1, LOG_FILE, "wind: a minute of %u frames: %s row %u, area %u, speed %.1f to %.1f yd/s, %.1f on average, now %.1f toward %.0f deg (%s)\n",
        s_samples, SourceName(s.source), s.row, s_areaId, s_minSpeed, s_maxSpeed, s_sumSpeed / s_samples, s.speed, heading, s_on.load() ? "on" : "off");
    s_sumSpeed = 0.0;
    s_minSpeed = 1e9f;
    s_maxSpeed = 0.0f;
    s_samples = 0;
}

}

void Configure(const Config& config) {
    s_config = config;
    s_on.store(config.on);
    Blizzard::Log::Printf(1, LOG_FILE, "wind: %s (speed x%g, storms x(1 + %g x intensity), default row %d, gusts %g over %g yd%s)\n",
        config.on ? "blowing" : "still", config.speedScale, config.stormGain, config.defaultSettings, config.gustWave, config.gustWavelength,
        config.forceSpeed >= 0.0f ? ", a fixed speed" : "");
}

const Config& Current() {
    return s_config;
}

void SetOn(bool on) {
    if (on == s_on.load()) {
        return;
    }
    Config c = s_config;
    c.on = on;
    Configure(c);
}

void LoadTablesWith(TableLoader loader) {
    s_loader = std::move(loader);
}

void SetWeather(uint32_t weatherId) {
    s_weatherId = weatherId;
}

void SetWeatherReader(WeatherReader reader) {
    s_weatherReader = reader;
}

void SetArea(uint32_t areaId) {
    s_areaId = areaId;
}

void Frame(float dt) {
    PollTables();
    ClientWeather weather = ReadWeather();
    Choice choice = UseRow(weather);
    s_field.Step(dt);

    float storm = StormScale(choice.source, weather.intensity, s_config.stormGain);
    State s;
    s.row = choice.row;
    s.source = choice.source;
    s.time = s_field.Time();
    s_field.Now(s.direction, s.speed);
    s.speed *= std::max(s_config.speedScale, 0.0f) * storm;
    s.gustWave = std::max(s_config.gustWave, 0.0f);
    s.gustWavelength = std::max(s_config.gustWavelength, 1.0f);
    if (s_config.forceSpeed >= 0.0f) {
        float heading = s_config.forceHeading * DEGREES;
        s.direction[0] = std::cos(heading);
        s.direction[1] = std::sin(heading);
        s.direction[2] = 0.0f;
        s.speed = s_config.forceSpeed;
        s.source = Source::Forced;
    }
    if (!s_on.load(std::memory_order_relaxed)) {
        s.speed = 0.0f;
    }
    Write(s);
    TellMinute(s);
}

bool At(double x, double y, double z, float (&velocity)[3]) {
    velocity[0] = velocity[1] = velocity[2] = 0.0f;
    State s;
    if (!s_on.load(std::memory_order_relaxed) || !Read(s) || !(s.speed > 0.0f)) {
        return false;
    }
    float gust = ModernM2::wind::GustAt(s.direction, s.speed, s.time, x, y, z, s.gustWave, s.gustWavelength);
    for (int32_t i = 0; i < 3; i++) {
        velocity[i] = s.direction[i] * s.speed * gust;
    }
    return true;
}

}
