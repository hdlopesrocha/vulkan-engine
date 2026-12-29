#pragma once

#include <memory>
#include <string>

#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/worldgen/WorldGenerationProgress.hpp"

// Result of one coordinator pass. On failure/cancellation data stays null and
// any previous cached world remains active (no partial publication).
struct WorldGenerationResult {
    bool success = false;
    bool cancelled = false;
    std::string error;
    std::shared_ptr<const WorldGenerationData> data;
    WorldGenerationProgress progress;
};
