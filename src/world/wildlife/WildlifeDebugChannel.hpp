#pragma once

#include <cstddef>
#include <cstdint>

enum class WildlifeDebugChannel : std::uint8_t {
    AnimalPositions = 0,
    MovementDirections,
    HomeRanges,
    HerdOrFlockBoundaries,
    MigrationRoutes,
    PerceptionRanges,
    FoodAvailability,
    HabitatSuitability,
    PredatorPreyRelationships,
    PopulationDensity,
    HealthAndEnergy,
    WaterAvailability,
    Count
};

inline constexpr std::size_t kWildlifeDebugChannelCount =
    static_cast<std::size_t>(WildlifeDebugChannel::Count);

inline const char* wildlifeDebugChannelName(WildlifeDebugChannel c) {
    switch (c) {
        case WildlifeDebugChannel::AnimalPositions:
            return "Animal Positions";
        case WildlifeDebugChannel::MovementDirections:
            return "Movement Directions";
        case WildlifeDebugChannel::HomeRanges: return "Home Ranges";
        case WildlifeDebugChannel::HerdOrFlockBoundaries:
            return "Herd/Flock Boundaries";
        case WildlifeDebugChannel::MigrationRoutes:
            return "Migration Routes";
        case WildlifeDebugChannel::PerceptionRanges: return "Perception Ranges";
        case WildlifeDebugChannel::FoodAvailability: return "Food Availability";
        case WildlifeDebugChannel::HabitatSuitability:
            return "Habitat Suitability";
        case WildlifeDebugChannel::PredatorPreyRelationships:
            return "Predator-Prey Relationships";
        case WildlifeDebugChannel::PopulationDensity:
            return "Population Density";
        case WildlifeDebugChannel::HealthAndEnergy:
            return "Health and Energy";
        case WildlifeDebugChannel::WaterAvailability:
            return "Water Availability";
        default: return "?";
    }
}
