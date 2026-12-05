// SPDX-License-Identifier: GPL-3.0-or-later
// A carried rig moved as its model was fitted (M2Rig.h): body places to (p - shift) / scale, and every length in a
// body's space (anchors, frames' origins, shapes, hull vertices, prismatic limits) divided by scale.

#ifndef ENGINE_SOURCE_MODEL2_M2RIGFIT_H
#define ENGINE_SOURCE_MODEL2_M2RIGFIT_H

#include "Engine/Source/Model2/M2Rig.h"

namespace ModernM2::format::phys {
struct Rig;
}

namespace M2Rig {

void Fit(ModernM2::format::phys::Rig& rig, const Carried& carried);

}

#endif
