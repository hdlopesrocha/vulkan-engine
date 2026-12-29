#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

// Initial landscape condition for Phase 14 long-term ecological evolution.
// These are simulation starting points, not hard biome switches: subsequent
// composition emerges from species traits, growth, competition and dispersal.
enum class EcologicalInitialCondition : std::uint8_t {
    BareGround = 0,
    PioneerGrassland,
    Shrubland,
    YoungWoodland,
    MatureForest,
    DisturbedForest,
    Count
};

inline constexpr std::size_t kEcologicalInitialConditionCount =
    static_cast<std::size_t>(EcologicalInitialCondition::Count);

inline const char* ecologicalInitialConditionName(
    EcologicalInitialCondition condition) {
    switch (condition) {
        case EcologicalInitialCondition::BareGround: return "Bare Ground";
        case EcologicalInitialCondition::PioneerGrassland:
            return "Pioneer Grassland";
        case EcologicalInitialCondition::Shrubland: return "Shrubland";
        case EcologicalInitialCondition::YoungWoodland:
            return "Young Woodland";
        case EcologicalInitialCondition::MatureForest: return "Mature Forest";
        case EcologicalInitialCondition::DisturbedForest:
            return "Disturbed Forest";
        default: return "?";
    }
}

inline const char* ecologicalInitialConditionKey(
    EcologicalInitialCondition condition) {
    switch (condition) {
        case EcologicalInitialCondition::BareGround: return "bare-ground";
        case EcologicalInitialCondition::PioneerGrassland:
            return "pioneer-grassland";
        case EcologicalInitialCondition::Shrubland: return "shrubland";
        case EcologicalInitialCondition::YoungWoodland: return "young-woodland";
        case EcologicalInitialCondition::MatureForest: return "mature-forest";
        case EcologicalInitialCondition::DisturbedForest:
            return "disturbed-forest";
        default: return "young-woodland";
    }
}

inline EcologicalInitialCondition ecologicalInitialConditionFromKey(
    const char* key) {
    if (!key) return EcologicalInitialCondition::YoungWoodland;
    if (std::string_view(key) == "bare-ground")
        return EcologicalInitialCondition::BareGround;
    if (std::string_view(key) == "pioneer-grassland")
        return EcologicalInitialCondition::PioneerGrassland;
    if (std::string_view(key) == "shrubland")
        return EcologicalInitialCondition::Shrubland;
    if (std::string_view(key) == "mature-forest")
        return EcologicalInitialCondition::MatureForest;
    if (std::string_view(key) == "disturbed-forest")
        return EcologicalInitialCondition::DisturbedForest;
    return EcologicalInitialCondition::YoungWoodland;
}
