// SPDX-License-Identifier: GPL-3.0-or-later
// The wind (M2Wind.h), ported from wxl-modern-m2 wind/Wind.cpp (dev d63e6d52) without its tables and weather hooks:
// the built-in breeze walked by the field, published under a sequence lock (one writer, readers anywhere).

#include "Engine/Source/Model2/M2Wind.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Model2/ModernM2/wind/Field.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace M2Wind {

namespace {

constexpr const char* LOG_FILE = "Logs/M2Physics.log";
constexpr float DEGREES = 0.0174532925f;

// What the frame publishes.
struct State {
    float time = 0.0f;      // seconds since the field started: a clock for phases
    float direction[3] = {}; // unit, where the air goes
    float speed = 0.0f;     // now, gusts included
    float gustWave = 0.0f;
    float gustWavelength = 1.0f;
};

Config s_config;
std::atomic<bool> s_on { true };
ModernM2::wind::Field s_field;
bool s_started = false;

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
    Blizzard::Log::Printf(1, LOG_FILE, "wind: a minute of %u frames: the built-in breeze, speed %.1f to %.1f yd/s, %.1f on average, now %.1f toward %.0f deg (%s)\n",
        s_samples, s_minSpeed, s_maxSpeed, s_sumSpeed / s_samples, s.speed, heading, s_on.load() ? "on" : "off");
    s_sumSpeed = 0.0;
    s_minSpeed = 1e9f;
    s_maxSpeed = 0.0f;
    s_samples = 0;
}

}

void Configure(const Config& config) {
    s_config = config;
    s_on.store(config.on);
    Blizzard::Log::Printf(1, LOG_FILE, "wind: %s (speed x%g, gusts %g over %g yd%s)\n", config.on ? "blowing" : "still",
        config.speedScale, config.gustWave, config.gustWavelength, config.forceSpeed >= 0.0f ? ", a fixed speed" : "");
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

void Frame(float dt) {
    if (!s_started) {
        s_started = true;
        s_field.Use(ModernM2::wind::Breeze());
        Blizzard::Log::Printf(1, LOG_FILE, "wind: the built-in breeze (WindSettings.db2 row 1's numbers): base %g yd/s, gusts %g to %g\n",
            s_field.Row().baseMag * s_config.speedScale, s_field.Min() * s_config.speedScale, s_field.Max() * s_config.speedScale);
    }
    s_field.Step(dt);

    State s;
    s.time = s_field.Time();
    s_field.Now(s.direction, s.speed);
    s.speed *= std::max(s_config.speedScale, 0.0f);
    s.gustWave = std::max(s_config.gustWave, 0.0f);
    s.gustWavelength = std::max(s_config.gustWavelength, 1.0f);
    if (s_config.forceSpeed >= 0.0f) {
        float heading = s_config.forceHeading * DEGREES;
        s.direction[0] = std::cos(heading);
        s.direction[1] = std::sin(heading);
        s.direction[2] = 0.0f;
        s.speed = s_config.forceSpeed;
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
