// SPDX-License-Identifier: GPL-3.0-or-later
// Run keys for doodad batching. CM2Scene::Animate groups combinable opaque batches by a key (HashDoodadElement,
// CM2Scene::SortDoodad), and CM2SceneRender::DrawBatchDoodad issues one draw per group after a single SetupLighting
// call taken from whichever model comes first. The client's key covers fog and sun colours, but not the point lights
// or the other inputs SetupLighting uploads: sun direction, the interior and shadow flags, and whether fog is enabled.
// Models differing only there would share a group and be lit as the first one. CM2Model::IsBatchDoodadCompatible
// already keeps point-lit models out of groups, so today the sun, flag and fog inputs are what separate groups; the
// lights are part of the key anyway so a group stays correct if lit models are ever allowed in. Behaviour follows
// wxl-modern-m2 (render/InstanceLights.hpp, MapLightInstances); the code is this project's own.

#ifndef ENGINE_SOURCE_MODEL2_M2INSTANCELIGHTS_H
#define ENGINE_SOURCE_MODEL2_M2INSTANCELIGHTS_H

#include <cstdint>
#include <cstring>
#include "Engine/Source/Model2/M2Light.h"

namespace M2InstanceLights {

constexpr uint32_t MAX_LIGHTS = sizeof(CM2Lighting::m_lights) / sizeof(CM2Lighting::m_lights[0]);

// The flags read from a run's first lighting: CShaderEffect::SetLocalLighting's interior shadow map, and
// CM2Scene::ComputeElementShaders' shadow.
constexpr uint32_t ZONE_FLAGS = CM2Lighting::INTERIOR | CM2Lighting::SHADOW_MAP_ALLOWED;

// Lighting inputs DrawBatchDoodad uses from the leading model that the client's key does not cover.
struct Key {
    const CM2Light* lights[MAX_LIGHTS];
    uint32_t lightCount;
    C3Vector sunDir;
    uint32_t flags;
    bool fogged;
};

inline Key KeyOf(const CM2Lighting& lighting) {
    Key key = {};
    key.lightCount = lighting.m_lightCount < MAX_LIGHTS ? lighting.m_lightCount : MAX_LIGHTS;
    for (uint32_t i = 0; i < key.lightCount; i++) {
        key.lights[i] = lighting.m_lights[i];
    }
    key.sunDir = lighting.m_sunDir;
    key.flags = lighting.m_flags & ZONE_FLAGS;
    key.fogged = lighting.m_fogScale > 0.0f;
    return key;
}

inline int32_t Order(uintptr_t a, uintptr_t b) {
    return a < b ? -1 : a > b ? 1 : 0;
}

// Three-way, as SortDoodad orders: 0 when one run may light both models.
inline int32_t Compare(const Key& a, const Key& b) {
    if (int32_t order = Order(a.lightCount, b.lightCount)) {
        return order;
    }
    for (uint32_t i = 0; i < a.lightCount; i++) {
        if (int32_t order = Order(reinterpret_cast<uintptr_t>(a.lights[i]), reinterpret_cast<uintptr_t>(b.lights[i]))) {
            return order;
        }
    }
    if (int32_t order = std::memcmp(&a.sunDir, &b.sunDir, sizeof(C3Vector))) {
        return order < 0 ? -1 : 1;
    }
    if (int32_t order = Order(a.flags, b.flags)) {
        return order;
    }
    return Order(a.fogged, b.fogged);
}

// Of the point lights alone: equal for keys Compare finds equal.
inline uint32_t Hash(const Key& key) {
    uint32_t hash = key.lightCount;
    for (uint32_t i = 0; i < key.lightCount; i++) {
        const uint64_t light = reinterpret_cast<uintptr_t>(key.lights[i]);
        hash = 19 * hash + static_cast<uint32_t>(light >> 4) + static_cast<uint32_t>(light >> 36);
    }
    return hash;
}

}

#endif
