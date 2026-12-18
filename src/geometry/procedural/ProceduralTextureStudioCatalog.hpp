#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/procedural/ProceduralTextureStudioDefinition.hpp"

// Cached catalogue of all 113 individual GPU SDF graph texture definitions, in
// the canonical source pack order (0..112). Definitions are built once on the
// CPU for authoring, validation, GPU-table packing and UI inspection; no CPU
// image/heightmap evaluation happens here.
const std::vector<ProceduralTextureStudioDefinition>&
proceduralTextureStudioDefinitions();
const ProceduralTextureStudioDefinition* proceduralTextureStudioDefinition(
    uint32_t baseIndex);
bool copyProceduralTextureStudioGraph(uint32_t baseIndex,
                                      ProceduralSdfGraph& out);
// Human-readable "nodes=N geo=... csg=... noise=... realism=..." summary.
const char* proceduralTextureQualityTierName(
    ProceduralTextureQualityTier tier);
