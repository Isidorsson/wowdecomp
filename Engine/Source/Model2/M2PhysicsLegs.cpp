// SPDX-License-Identifier: GPL-3.0-or-later
// A wearer's legs for the model physics (M2PhysicsDetail.h), ported from wxl-modern-m2 physics/PhysicsLegs.cpp (dev
// d63e6d52): the bone chains from its foot attachments up to the pelvis, found once for each shared model and kept.
// Retail's rigs carry no leg shape, so a cloak is kept off its wearer's legs by these.

#include "Engine/Source/Model2/M2PhysicsDetail.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Model2/M2Data.h"
#include "Engine/Source/Model2/M2Shared.h"

#include <algorithm>
#include <mutex>

namespace M2Physics::Detail {

namespace {

constexpr uint32_t LEFT_FOOT = 47;
constexpr uint32_t RIGHT_FOOT = 48;
constexpr size_t MAX_CHAIN = 64;
constexpr float SAME_PIVOT = 0.05f; // yards: an ankle bone at the foot's pivot is left out

std::vector<uint16_t> Up(const M2Data* data, int32_t bone) {
    std::vector<uint16_t> chain;
    uint32_t count = data->m_bones.m_count;
    for (; bone >= 0 && static_cast<uint32_t>(bone) < count && chain.size() < MAX_CHAIN; bone = data->m_bones[bone].m_parentIndex) {
        chain.push_back(static_cast<uint16_t>(bone));
    }
    return chain;
}

// From the foot attachments up their bones to the first bone both feet hang from, keeping the bones whose pivot
// moved from the last kept one (a knee, a hip).
std::unique_ptr<Legs> FindLegs(const CM2Shared* shared) {
    auto legs = std::make_unique<Legs>();
    const M2Data* data = shared->m_data;
    uint32_t count = data->m_bones.m_count;
    int32_t feet[2] = { -1, -1 };
    for (uint32_t i = 0; i < data->m_attachments.m_count; i++) {
        const M2Attachment& attachment = data->m_attachments[i];
        if ((attachment.m_id == LEFT_FOOT || attachment.m_id == RIGHT_FOOT) && attachment.m_bone < count) {
            feet[attachment.m_id - LEFT_FOOT] = attachment.m_bone;
        }
    }
    if (feet[0] < 0 || feet[1] < 0) {
        return legs;
    }

    std::vector<uint16_t> left = Up(data, feet[0]);
    std::vector<uint16_t> right = Up(data, feet[1]);
    for (int32_t leg = 0; leg < 2; leg++) {
        const auto& chain = leg ? right : left;
        const auto& other = leg ? left : right;
        std::vector<uint16_t> kept;
        for (uint16_t b : chain) {
            if (std::find(other.begin(), other.end(), b) != other.end()) {
                break; // the pelvis
            }
            const C3Vector& at = data->m_bones[b].m_pivot;
            if (!kept.empty()) {
                const C3Vector& q = data->m_bones[kept.back()].m_pivot;
                float dx = at.x - q.x;
                float dy = at.y - q.y;
                float dz = at.z - q.z;
                if (dx * dx + dy * dy + dz * dz < SAME_PIVOT * SAME_PIVOT) {
                    continue;
                }
            }
            kept.push_back(b);
        }
        if (kept.size() >= 2) {
            legs->chains.push_back(std::move(kept));
        }
    }
    return legs;
}

}

const Legs* LegsOf(const CM2Shared* shared) {
    {
        std::shared_lock lock(g_legLock);
        auto it = g_legs.find(shared);
        if (it != g_legs.end()) {
            return it->second.get();
        }
    }

    auto legs = FindLegs(shared);
    std::unique_lock lock(g_legLock);
    auto& slot = g_legs[shared];
    if (!slot) {
        size_t bones = 0;
        for (const auto& chain : legs->chains) {
            bones += chain.size();
        }
        if (legs->chains.size() == 2) {
            Blizzard::Log::Printf(1, LOG_FILE, "physics: %s: the wearer's legs: %zu pivots in 2 legs, from the foot attachments up to the pelvis\n",
                shared->m_fileName, bones);
        } else {
            Blizzard::Log::Printf(1, LOG_FILE, "physics: %s: the wearer's legs: none (no foot attachments 47 and 48, or no bone between them and the pelvis)\n",
                shared->m_fileName);
        }
        slot = std::move(legs);
    }
    return slot.get();
}

}
