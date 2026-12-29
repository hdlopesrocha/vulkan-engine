#pragma once

#include <cstddef>
#include <cstdint>

// CPU diagnostic channels for persistent ecological evolution and offline maps.
enum class EcologicalDebugChannel : std::uint8_t {
    SpeciesDistribution = 0,
    VegetationAge,
    Biomass,
    HealthStress,
    CanopyDensity,
    Regeneration,
    Mortality,
    Succession,
    Biodiversity,
    DeadwoodLitter,
    SeedBank,
    Representation,
    Count
};

inline constexpr std::size_t kEcologicalDebugChannelCount =
    static_cast<std::size_t>(EcologicalDebugChannel::Count);

inline const char* ecologicalDebugChannelName(EcologicalDebugChannel channel) {
    switch (channel) {
        case EcologicalDebugChannel::SpeciesDistribution:
            return "Species Distribution";
        case EcologicalDebugChannel::VegetationAge: return "Vegetation Age";
        case EcologicalDebugChannel::Biomass: return "Biomass";
        case EcologicalDebugChannel::HealthStress: return "Health and Stress";
        case EcologicalDebugChannel::CanopyDensity:
            return "Canopy Density";
        case EcologicalDebugChannel::Regeneration: return "Regeneration";
        case EcologicalDebugChannel::Mortality: return "Mortality";
        case EcologicalDebugChannel::Succession: return "Ecological Succession";
        case EcologicalDebugChannel::Biodiversity: return "Biodiversity";
        case EcologicalDebugChannel::DeadwoodLitter:
            return "Deadwood and Litter";
        case EcologicalDebugChannel::SeedBank: return "Seed Bank";
        case EcologicalDebugChannel::Representation:
            return "Spatial Representation";
        default: return "?";
    }
}
