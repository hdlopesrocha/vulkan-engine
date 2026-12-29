#pragma once

#include <cstdint>
#include <string>

#include "src/world/worldgen/WorldGenerationStage.hpp"

// Live/completed progress snapshot for UI, logs and cancellation tests.
struct WorldGenerationProgress {
    bool valid = false;
    bool running = false;
    bool cancelled = false;
    bool failed = false;
    WorldGenerationStage currentStage = WorldGenerationStage::Foundation;
    WorldGenerationStageMask enabledStages = 0;
    WorldGenerationStageMask completedStages = 0;
    WorldGenerationStageMask rebuiltStages = 0;
    WorldGenerationStageMask reusedStages = 0;
    WorldGenerationStageMask failedStages = 0;
    float stageProgress = 0.0f;
    float overallProgress = 0.0f;
    std::string message;
    std::string error;
};
