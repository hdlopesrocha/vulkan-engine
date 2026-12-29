#pragma once

#include <cstdint>

// Representation model selected per species profile:
//  - Individual: visible/behaviourally important insects (bees/butterflies/
//    beetles/grasshoppers) tracked as persistent individuals near focus.
//  - Colony: social insects (bees/ants) with aggregated colony state.
//  - SpatialPopulation: small organisms (aphids/woodlice) aggregated per cell.
//  - SoilField: earthworms/microorganisms/saprotrophic fungi as aggregated
//    biomass/activity fields.
//  - FungalNetwork: mycorrhizal fungi as a spatial host/connectivity network.
enum class InvertebrateRepresentation : std::uint8_t {
    Individual = 0,
    Colony,
    SpatialPopulation,
    SoilField,
    FungalNetwork,
    Count
};

inline const char* invertebrateRepresentationName(
    InvertebrateRepresentation r) {
    switch (r) {
        case InvertebrateRepresentation::Individual: return "Individual";
        case InvertebrateRepresentation::Colony: return "Colony";
        case InvertebrateRepresentation::SpatialPopulation:
            return "Spatial Population";
        case InvertebrateRepresentation::SoilField: return "Soil Field";
        case InvertebrateRepresentation::FungalNetwork:
            return "Fungal Network";
        default: return "?";
    }
}
