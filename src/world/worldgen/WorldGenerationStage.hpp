#pragma once

#include <cstddef>
#include <cstdint>

// Ordered conceptual generation stages (Phase 11). A-I map to foundation,
// geological structure, climate, hydrology, landscape evolution, surface
// formation, ecosystems, linear features and environment preparation.
enum class WorldGenerationStage : std::uint8_t {
    Foundation = 0,
    GeologicalStructure,
    Climate,
    Hydrology,
    LandscapeEvolution,
    SurfaceFormation,
    Ecosystems,
    LinearFeatures,
    EnvironmentPreparation,
    Count
};

inline constexpr std::size_t kWorldGenerationStageCount =
    static_cast<std::size_t>(WorldGenerationStage::Count);

using WorldGenerationStageMask = std::uint16_t;
inline constexpr WorldGenerationStageMask kAllWorldGenerationStagesMask =
    static_cast<WorldGenerationStageMask>(
        (1u << static_cast<unsigned>(WorldGenerationStage::Count)) - 1u);

inline constexpr WorldGenerationStageMask worldGenerationStageBit(
    WorldGenerationStage stage) {
    return static_cast<WorldGenerationStageMask>(
        1u << static_cast<unsigned>(stage));
}

const char* worldGenerationStageName(WorldGenerationStage stage);
const char* worldGenerationStageLetter(WorldGenerationStage stage);
const char* worldGenerationStageAlgorithmVersion(WorldGenerationStage stage);
WorldGenerationStage worldGenerationStageFromName(const char* name);
WorldGenerationStage worldGenerationStageFromValue(int value);
