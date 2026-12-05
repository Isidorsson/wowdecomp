# Notice

## Provenance

This source tree is a fork of [SatyPardus/wowdecomp](https://github.com/SatyPardus/wowdecomp),
which is itself a decompilation of the World of Warcraft 3.3.5a client (`Wow.exe`, build 12340),
a work owned by Blizzard Entertainment.

Upstream carries no license, and a decompilation cannot be licensed by the party that produced it.
No copyright grant is therefore made or implied over this tree, and none is received by forking it.

## What this means in practice

- No `LICENSE` file sits at the root of this repository, and adding one would assert rights nobody
  in the chain holds.
- This repository is source, not a distribution. No game binary and no game asset is published here.
- Building it requires an original 3.3.5a client installation that the builder already owns.

## What is separately licensed

Code written for this fork and owned outright is published elsewhere under its own terms:

- [WarcraftXL/sdk](https://github.com/WarcraftXL/sdk) -- the mod contract, MIT.

Third-party components vendored under `ThirdParty/` keep the licenses they shipped with.

## Ported from WarcraftXL-Extensions

Files ported from [WarcraftXL-Extensions](https://github.com/WarcraftXL-Extensions) keep its GPL-3.0-or-later
license and say so in an SPDX line at their top:

| Files | Ported from |
| --- | --- |
| `WoW/Source/WorldClient/ModernWmo.*`, `WoW/Source/WorldClient/ModernWmoLoad.*`, `Tools/Tests/ModernWmoTests.cpp` | wxl-modern-wmo, branch `dev`, commit `ba6c6d9b` |
| `Engine/Source/Model2/ModernM2/` (rig reader, solver, wind field: kept as upstream lays them out), `Engine/Source/Model2/M2Physics*`, `Engine/Source/Model2/M2Wind*`, `Engine/Source/Retail/WindTables.*`, `Tools/Tests/ModernM2/`, `Tools/Tests/WindTablesTests.cpp`, `Engine/Source/Model2/M2ParticleLayers.*`, `Engine/Source/Model2/Programs/ParticleLayers*.hlsl`, `Engine/Source/Services/ParticleLayers.*`, `Tools/Tests/ParticleLayersTests.cpp`, `Engine/Source/Model2/M2RibbonCurve.*`, `Engine/Source/Services/RibbonCurve.*`, `Tools/Tests/RibbonCurveTests.cpp` | wxl-modern-m2, branch `dev`, commit `d63e6d52` |
