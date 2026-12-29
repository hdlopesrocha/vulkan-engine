#pragma once

#include <cstddef>
#include <cstdint>

// Continuous ecological community classes. A cell stores a normalized weight
// for every biome; the dominant biome is only the largest component, not a
// hard classification boundary.
enum class EcosystemBiome : std::uint8_t {
    MediterraneanWoodland = 0,
    TemperateMixedForest,
    ConiferousForest,
    Alpine,
    Grassland,
    Shrubland,
    RiparianWoodland,
    Wetland,
    SemiArid,
    Count
};

inline constexpr std::size_t kEcosystemBiomeCount =
    static_cast<std::size_t>(EcosystemBiome::Count);

inline const char* ecosystemBiomeName(EcosystemBiome biome) {
    switch (biome) {
        case EcosystemBiome::MediterraneanWoodland: return "Mediterranean Woodland";
        case EcosystemBiome::TemperateMixedForest: return "Temperate Mixed Forest";
        case EcosystemBiome::ConiferousForest: return "Coniferous Forest";
        case EcosystemBiome::Alpine: return "Alpine Vegetation";
        case EcosystemBiome::Grassland: return "Grassland";
        case EcosystemBiome::Shrubland: return "Shrubland";
        case EcosystemBiome::RiparianWoodland: return "Riparian Woodland";
        case EcosystemBiome::Wetland: return "Wetland Vegetation";
        case EcosystemBiome::SemiArid: return "Semi-arid Vegetation";
        default: return "?";
    }
}
