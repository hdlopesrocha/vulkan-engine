#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/procedural/lab/ProceduralTextureLabState.hpp"

// Deterministic CPU mirror of the lab composition coverage model. Entry
// amounts and background coverage are completely independent from the
// internal component fractions inside each material's settings.
std::vector<uint32_t> labActiveEntryIndices(const ProceduralTextureLabState& state);
std::vector<float> labNormalizedEntryWeights(const ProceduralTextureLabState& state,
                                             const std::vector<uint32_t>& active);
float labNormalizedBackgroundCoverage(const ProceduralTextureLabState& state,
                                      bool hasActiveEntries);
float labMaterialCoverage(const ProceduralTextureLabState& state,
                          bool hasActiveEntries);
void sanitizeLabState(ProceduralTextureLabState& state);
