#pragma once

#include <cstdint>
#include <string>

#include "src/world/worldgen/WorldGenerationStage.hpp"
#include "src/world/worldgen/WorldGenerationStageStatus.hpp"

// Compact per-stage result stored in the world generation manifest.
struct WorldGenerationStageResult {
    WorldGenerationStage stage = WorldGenerationStage::Foundation;
    WorldGenerationStageStatus status =
        WorldGenerationStageStatus::Pending;
    std::uint64_t configHash = 0;
    std::uint64_t outputId = 0;
    bool regional = false;
    double durationMs = 0.0;
    std::string message;
};
