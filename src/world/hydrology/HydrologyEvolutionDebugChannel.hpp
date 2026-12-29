#pragma once

#include <cstddef>
#include <cstdint>

// CPU diagnostic channels for Phase 13 hydrological landscape evolution and
// offline maps. Data previews only; no GPU debug passes/textures.
enum class HydrologyEvolutionDebugChannel : std::uint8_t {
    RiverDischarge = 0,
    ChannelMigration,
    FloodExtent,
    SedimentConcentration,
    Deposition,
    Erosion,
    Groundwater,
    LakeDepth,
    DeltaEvolution,
    Wetlands,
    Waterfalls,
    AlluvialProvenance,
    Count
};

inline constexpr std::size_t kHydrologyEvolutionDebugChannelCount =
    static_cast<std::size_t>(HydrologyEvolutionDebugChannel::Count);

inline const char* hydrologyEvolutionDebugChannelName(
    HydrologyEvolutionDebugChannel channel) {
    switch (channel) {
        case HydrologyEvolutionDebugChannel::RiverDischarge:
            return "River Discharge";
        case HydrologyEvolutionDebugChannel::ChannelMigration:
            return "Channel Migration";
        case HydrologyEvolutionDebugChannel::FloodExtent:
            return "Flood Extent";
        case HydrologyEvolutionDebugChannel::SedimentConcentration:
            return "Sediment Concentration";
        case HydrologyEvolutionDebugChannel::Deposition:
            return "Deposition";
        case HydrologyEvolutionDebugChannel::Erosion: return "Erosion";
        case HydrologyEvolutionDebugChannel::Groundwater:
            return "Groundwater";
        case HydrologyEvolutionDebugChannel::LakeDepth: return "Lake Depth";
        case HydrologyEvolutionDebugChannel::DeltaEvolution:
            return "Delta Evolution";
        case HydrologyEvolutionDebugChannel::Wetlands: return "Wetlands";
        case HydrologyEvolutionDebugChannel::Waterfalls: return "Waterfalls";
        case HydrologyEvolutionDebugChannel::AlluvialProvenance:
            return "Alluvial Provenance";
        default: return "?";
    }
}
