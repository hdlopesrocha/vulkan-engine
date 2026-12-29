#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/worldgen/WorldGenerationStage.hpp"
#include "src/world/worldgen/WorldGenerationStageResult.hpp"

// Compact, deterministic world-generation manifest. It records identity,
// seed, algorithm versions, stage configuration hashes, dependencies, stage
// completion/output identifiers and selected compact metadata; it never
// stores octree or large runtime structures. Wall-clock timings are kept out
// of the serialized representation so manifests reproduce byte-identically.
struct WorldGenerationManifest {
    static constexpr int kFormatVersion = 1;

    bool valid = false;
    int formatVersion = kFormatVersion;
    std::string worldId;
    std::string algorithmVersion;
    std::uint32_t seed = 0u;
    std::uint64_t configHash = 0u;
    WorldGenerationStageMask enabledStages = 0u;
    WorldGenerationStageMask completedStages = 0u;
    WorldGenerationStageMask rebuiltStages = 0u;
    WorldGenerationStageMask reusedStages = 0u;
    WorldGenerationStageMask skippedStages = 0u;
    std::array<WorldGenerationStageMask, kWorldGenerationStageCount>
        prerequisiteMasks{};
    std::array<WorldGenerationStageResult, kWorldGenerationStageCount> stages{};
    std::string lastRegion;

    bool complete() const;
    bool compatible(const std::string& version) const;
    const WorldGenerationStageResult* stageResult(
        WorldGenerationStage stage) const;
    std::uint64_t outputId(WorldGenerationStage stage) const;
    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
