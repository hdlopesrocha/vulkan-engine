#pragma once

#include <cstdint>

// CPU diagnostic channels exposed by the Open World ecosystem widget preview
// and offline ecosystem map generator. These are selectable data channels,
// not additional GPU render passes or descriptor bindings.
enum class EcosystemDebugChannel : std::uint8_t {
    SpeciesSuitability = 0,
    BiomeComposition,
    SpeciesDensity,
    CanopyCoverage,
    CompetitionPressure,
    SoilRootInfluence,
    SuccessionStage,
    DisturbanceHistory,
    ForestFloor,
    GroundCover,
    SeasonalResponse,
    SpeciesRichness,
    Count
};

inline constexpr std::size_t kEcosystemDebugChannelCount =
    static_cast<std::size_t>(EcosystemDebugChannel::Count);

inline const char* ecosystemDebugChannelName(EcosystemDebugChannel channel) {
    switch (channel) {
        case EcosystemDebugChannel::SpeciesSuitability:
            return "Species Suitability";
        case EcosystemDebugChannel::BiomeComposition:
            return "Biome Composition";
        case EcosystemDebugChannel::SpeciesDensity:
            return "Species Density";
        case EcosystemDebugChannel::CanopyCoverage:
            return "Canopy Coverage";
        case EcosystemDebugChannel::CompetitionPressure:
            return "Competition Pressure";
        case EcosystemDebugChannel::SoilRootInfluence:
            return "Soil and Root Influence";
        case EcosystemDebugChannel::SuccessionStage:
            return "Succession Stage";
        case EcosystemDebugChannel::DisturbanceHistory:
            return "Disturbance History";
        case EcosystemDebugChannel::ForestFloor:
            return "Forest Floor";
        case EcosystemDebugChannel::GroundCover:
            return "Shrub and Ground Cover";
        case EcosystemDebugChannel::SeasonalResponse:
            return "Seasonal Response";
        case EcosystemDebugChannel::SpeciesRichness:
            return "Species Richness";
        default:
            return "?";
    }
}
