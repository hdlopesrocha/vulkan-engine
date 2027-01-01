#pragma once

#include <cstdint>

// CPU diagnostic channels for geological time inspection and offline maps.
// These are data previews only, not GPU render passes/bindings.
enum class GeologicalDebugChannel : std::uint8_t {
    Elevation = 0,
    TectonicUplift,
    TectonicSubsidence,
    Folding,
    Faulting,
    ErosionDepth,
    DepositionThickness,
    SedimentThickness,
    Weathering,
    StrataAge,
    SurfaceMaterial,
    GlacierExtent,
    GlacierThickness,
    CoastalErosion,
    CoastalDeposition,
    VolcanicDeposit,
    SeaLevelShoreline,
    Resistance,
    BedrockRockType,
    Porosity,
    Permeability,
    WeatheringSusceptibility,
    RiverIncision,
    SoilDepth,
    Drainage,
    Count
};

inline constexpr std::size_t kGeologicalDebugChannelCount =
    static_cast<std::size_t>(GeologicalDebugChannel::Count);

inline const char* geologicalDebugChannelName(
    GeologicalDebugChannel channel) {
    switch (channel) {
        case GeologicalDebugChannel::Elevation: return "Elevation";
        case GeologicalDebugChannel::TectonicUplift: return "Tectonic Uplift";
        case GeologicalDebugChannel::TectonicSubsidence:
            return "Tectonic Subsidence";
        case GeologicalDebugChannel::Folding: return "Folding";
        case GeologicalDebugChannel::Faulting: return "Faulting";
        case GeologicalDebugChannel::ErosionDepth: return "Erosion Depth";
        case GeologicalDebugChannel::DepositionThickness:
            return "Deposition Thickness";
        case GeologicalDebugChannel::SedimentThickness:
            return "Sediment Thickness";
        case GeologicalDebugChannel::Weathering: return "Weathering";
        case GeologicalDebugChannel::StrataAge: return "Strata Age";
        case GeologicalDebugChannel::SurfaceMaterial:
            return "Surface Material";
        case GeologicalDebugChannel::GlacierExtent: return "Glacier Extent";
        case GeologicalDebugChannel::GlacierThickness:
            return "Glacier Thickness";
        case GeologicalDebugChannel::CoastalErosion:
            return "Coastal Erosion";
        case GeologicalDebugChannel::CoastalDeposition:
            return "Coastal Deposition";
        case GeologicalDebugChannel::VolcanicDeposit:
            return "Volcanic Deposit";
        case GeologicalDebugChannel::SeaLevelShoreline:
            return "Sea-Level / Shoreline";
        case GeologicalDebugChannel::Resistance: return "Rock Resistance";
        case GeologicalDebugChannel::BedrockRockType: return "Bedrock Rock Type";
        case GeologicalDebugChannel::Porosity: return "Rock Porosity";
        case GeologicalDebugChannel::Permeability: return "Rock Permeability";
        case GeologicalDebugChannel::WeatheringSusceptibility:
            return "Weathering Susceptibility";
        case GeologicalDebugChannel::RiverIncision: return "River Incision";
        case GeologicalDebugChannel::SoilDepth: return "Soil Depth";
        case GeologicalDebugChannel::Drainage: return "Drainage";
        default: return "?";
    }
}
