#pragma once

#include <cstddef>
#include <cstdint>

// Discrete reporting label for the continuous succession progress stored by
// the ecosystem field. Stage values are ordered from unvegetated ground to a
// mature forest; transition boundaries are reporting aids, not simulation
// thresholds.
enum class EcosystemSuccessionStage : std::uint8_t {
    BareGround = 0,
    Pioneer,
    GrassShrub,
    YoungWoodland,
    DevelopingForest,
    MatureForest,
    Count
};

inline constexpr std::size_t kEcosystemSuccessionStageCount =
    static_cast<std::size_t>(EcosystemSuccessionStage::Count);

inline constexpr const char* kEcosystemSuccessionStageNames[] = {
    "Bare Ground", "Pioneer", "Grass and Shrub",
    "Young Woodland", "Developing Forest", "Mature Forest"};

inline EcosystemSuccessionStage ecosystemSuccessionStageFromProgress(
    float progress) {
    const int stage = progress < 0.5f ? 0
        : progress < 1.5f ? 1
        : progress < 2.5f ? 2
        : progress < 3.5f ? 3
        : progress < 4.5f ? 4
        : 5;
    return static_cast<EcosystemSuccessionStage>(stage);
}

inline const char* ecosystemSuccessionStageName(
    EcosystemSuccessionStage stage) {
    const int index = static_cast<int>(stage);
    if (index < 0 || index >= static_cast<int>(EcosystemSuccessionStage::Count))
        return "?";
    return kEcosystemSuccessionStageNames[index];
}
