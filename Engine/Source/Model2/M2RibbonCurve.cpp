// SPDX-License-Identifier: GPL-3.0-or-later
// Which model ribbons are drawn as a curve (M2RibbonCurve.h).

#include "Engine/Source/Model2/M2RibbonCurve.h"

#include "Engine/Source/BlizzardCore/Source/System/Log/Log.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Model2/M2Shared.h"
#include "Engine/Source/Services/RibbonCurve.h"
#include <cctype>
#include <unordered_set>

namespace M2RibbonCurve {

namespace {

constexpr const char* LOG_FILE = "Logs/M2Particles.log";
// The converter names a retail model retail\<file data id>.m2 (Engine/Source/Retail).
constexpr const char RETAIL_PREFIX[] = "retail";
constexpr size_t RETAIL_PREFIX_LENGTH = sizeof(RETAIL_PREFIX) - 1;

int32_t s_mode = MODE_RETAIL;
std::unordered_set<const CM2Shared*> s_told;

bool IsRetail(const char* fileName) {
    for (size_t i = 0; i < RETAIL_PREFIX_LENGTH; i++) {
        if (std::tolower(static_cast<unsigned char>(fileName[i])) != RETAIL_PREFIX[i]) {
            return false;
        }
    }
    return fileName[RETAIL_PREFIX_LENGTH] == '\\' || fileName[RETAIL_PREFIX_LENGTH] == '/';
}

}

bool IsRetail(const CM2Model* model) {
    return model && model->m_shared && IsRetail(model->m_shared->m_fileName);
}

uint32_t StepsFor(const CM2Model* model) {
    if (s_mode == MODE_CHORDS || !model || !model->m_shared) {
        return 0;
    }
    return s_mode == MODE_EVERY || IsRetail(model) ? RibbonCurve::STEPS : 0;
}

void Drawn(const CM2Model* model, uint32_t index, uint32_t edges, uint32_t points) {
    if (!points || !model || !model->m_shared || !s_told.insert(model->m_shared).second) {
        return;
    }
    Blizzard::Log::Printf(1, LOG_FILE, "ribbon curve: %s: ribbon %u drawn as a curve, %u edges -> %u points (%u steps between two edges)\n",
        model->m_shared->m_fileName, index, edges, points, RibbonCurve::STEPS);
}

void SetMode(int32_t mode) {
    s_mode = mode < MODE_CHORDS ? MODE_CHORDS : mode > MODE_EVERY ? MODE_EVERY : mode;
}

}
