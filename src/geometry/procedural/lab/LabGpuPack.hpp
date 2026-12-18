#pragma once

#include "src/core/types/ProceduralSdfSettings.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralLabGpuTable.hpp"
#include "src/geometry/procedural/lab/ProceduralTextureLabState.hpp"

// Packs the CPU lab document into the compact fixed-size GPU table. Active
// entries are selected deterministically (enabled, amount > 0, SDF enabled),
// capped by distribution.maxActiveMaterials, normalized by relative amount and
// packed independently from each material's internal component fractions.
ProceduralLabGpuTable packProceduralLabGpuTable(
    const ProceduralTextureLabState& state,
    const ProceduralSdfSettings* quality = nullptr);
