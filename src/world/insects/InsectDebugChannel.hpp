#pragma once

#include <cstddef>
#include <cstdint>

enum class InsectDebugChannel : std::uint8_t {
    PollinatorActivity = 0,
    FlowerVisitation,
    PollinationSuccess,
    FlowerAvailability,
    InsectPopulation,
    ColonyDensity,
    SoilOrganismActivity,
    DecompositionRate,
    FungalBiomass,
    OrganicMatterTurnover,
    MycorrhizalConnectivity,
    HerbivoryPressure,
    FoodWebActivity,
    PlantReproductiveSuccess,
    Count
};

inline constexpr std::size_t kInsectDebugChannelCount =
    static_cast<std::size_t>(InsectDebugChannel::Count);

inline const char* insectDebugChannelName(InsectDebugChannel c) {
    switch (c) {
        case InsectDebugChannel::PollinatorActivity:
            return "Pollinator Activity";
        case InsectDebugChannel::FlowerVisitation:
            return "Flower Visitation";
        case InsectDebugChannel::PollinationSuccess:
            return "Pollination Success";
        case InsectDebugChannel::FlowerAvailability:
            return "Flower Availability";
        case InsectDebugChannel::InsectPopulation:
            return "Insect Population";
        case InsectDebugChannel::ColonyDensity: return "Colony Density";
        case InsectDebugChannel::SoilOrganismActivity:
            return "Soil Organism Activity";
        case InsectDebugChannel::DecompositionRate:
            return "Decomposition Rate";
        case InsectDebugChannel::FungalBiomass: return "Fungal Biomass";
        case InsectDebugChannel::OrganicMatterTurnover:
            return "Organic Matter Turnover";
        case InsectDebugChannel::MycorrhizalConnectivity:
            return "Mycorrhizal Connectivity";
        case InsectDebugChannel::HerbivoryPressure:
            return "Herbivory Pressure";
        case InsectDebugChannel::FoodWebActivity:
            return "Food-Web Activity";
        case InsectDebugChannel::PlantReproductiveSuccess:
            return "Plant Reproductive Success";
        default: return "?";
    }
}
