#pragma once

#include <cstdint>

#include "src/world/worldgen/WorldGenerationStage.hpp"

// Stable deterministic 64-bit mixing used for world identity, stage config
// hashes and output identifiers (not platform RNG state).
std::uint64_t worldGenerationSplitMix64(std::uint64_t value);

// Derives an independent deterministic stream seed from a global world seed,
// a stable stage identifier and an optional base/stage seed and substream. A
// change to one stage's config/seed does not alter any other stage's stream.
std::uint32_t worldGenerationStageSeed(std::uint32_t worldSeed,
                                       WorldGenerationStage stage,
                                       std::uint32_t baseSeed = 0u,
                                       std::uint32_t stream = 0u);
