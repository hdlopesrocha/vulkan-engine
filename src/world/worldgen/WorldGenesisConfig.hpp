#pragma once

#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/worldgen/WorldGenerationQuality.hpp"
#include "src/world/worldgen/WorldGenerationStage.hpp"

// Orchestration block serialized as terrainConfiguration.worldGenesis.
// Disabled by default so all existing Open World scenes preserve exact legacy
// generation and placement behavior.
struct WorldGenesisConfig {
    bool enabled = false;
    std::uint32_t seed = 0x574F524Cu;
    WorldGenerationQuality quality = WorldGenerationQuality::Standard;
    float resolutionScale = 1.0f;
    float worldSizeMeters = 8192.0f;
    float chunkSizeMeters = 512.0f;
    WorldGenerationStageMask enabledStages = kAllWorldGenerationStagesMask;
    bool preserveAuthoredLinearFeatures = true;
    bool allowRegionalGeneration = true;
    // Runtime request mask: stages explicitly forced to regenerate on the next
    // generation pass. Not serialized into saved scene files.
    WorldGenerationStageMask regenerateStageMask = 0u;

    void sanitize();
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
