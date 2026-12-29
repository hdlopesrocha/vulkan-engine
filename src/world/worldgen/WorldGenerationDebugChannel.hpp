#pragma once

#include <cstddef>
#include <cstdint>

// CPU diagnostic channels for the Phase 11 world-generation preview and
// offline maps. These are data channels, not GPU render passes/bindings.
enum class WorldGenerationDebugChannel : std::uint8_t {
    GeologicalRegions = 0,
    Elevation,
    Slope,
    Climate,
    Precipitation,
    Watersheds,
    Rivers,
    Erosion,
    Soil,
    Materials,
    Biomes,
    SpeciesDensity,
    StageBoundaries,
    Count
};

inline constexpr std::size_t kWorldGenerationDebugChannelCount =
    static_cast<std::size_t>(WorldGenerationDebugChannel::Count);

inline const char* worldGenerationDebugChannelName(
    WorldGenerationDebugChannel channel) {
    switch (channel) {
        case WorldGenerationDebugChannel::GeologicalRegions:
            return "Geological Regions";
        case WorldGenerationDebugChannel::Elevation: return "Elevation";
        case WorldGenerationDebugChannel::Slope: return "Slope";
        case WorldGenerationDebugChannel::Climate: return "Climate";
        case WorldGenerationDebugChannel::Precipitation:
            return "Precipitation";
        case WorldGenerationDebugChannel::Watersheds: return "Watersheds";
        case WorldGenerationDebugChannel::Rivers: return "Rivers";
        case WorldGenerationDebugChannel::Erosion: return "Erosion";
        case WorldGenerationDebugChannel::Soil: return "Soil";
        case WorldGenerationDebugChannel::Materials: return "Materials";
        case WorldGenerationDebugChannel::Biomes: return "Biomes";
        case WorldGenerationDebugChannel::SpeciesDensity:
            return "Species Density";
        case WorldGenerationDebugChannel::StageBoundaries:
            return "Generation Stage Boundaries";
        default: return "?";
    }
}
