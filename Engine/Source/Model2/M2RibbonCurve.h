// SPDX-License-Identifier: GPL-3.0-or-later
// Which model ribbons are drawn as a curve between their edges, as retail draws them (Engine/Source/Services/RibbonCurve.h),
// ported from wxl-modern-m2 render/RibbonCurve.cpp (dev d63e6d52). CM2SceneRender::DrawRibbon asks StepsFor before the
// emitter's Render, which builds the curve in place of the client's straight chords. The CVar modelRibbonCurve: 0 the
// client's chords, 1 retail models' ribbons (the default), 2 every ribbon.

#ifndef ENGINE_SOURCE_MODEL2_M2RIBBONCURVE_H
#define ENGINE_SOURCE_MODEL2_M2RIBBONCURVE_H

#include <cstdint>

class CM2Model;

namespace M2RibbonCurve {

enum Mode : int32_t {
    MODE_CHORDS = 0,
    MODE_RETAIL = 1,
    MODE_EVERY = 2,
};

// Whether the model is a converted retail model (retail\<file data id>.m2).
bool IsRetail(const CM2Model* model);

// The steps the model's ribbon cuts each segment into, 0 for the client's chords.
uint32_t StepsFor(const CM2Model* model);

// After the ribbon's draw: each model's first ribbon drawn as a curve (points not 0) is logged once.
void Drawn(const CM2Model* model, uint32_t index, uint32_t edges, uint32_t points);

// Out-of-range values are clamped.
void SetMode(int32_t mode);

}

#endif
