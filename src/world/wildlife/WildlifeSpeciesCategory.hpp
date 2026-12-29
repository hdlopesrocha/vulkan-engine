#pragma once

#include <cstddef>
#include <cstdint>

// Ecological category of a wildlife species profile. The simulation core is
// data-driven; these categories select default interpretation of diet,
// locomotion and social behaviour without hard-coding individual species.
enum class WildlifeSpeciesCategory : std::uint8_t {
    Herbivore = 0,
    Carnivore,
    Omnivore,
    Insectivore,
    Bird,
    SmallMammal,
    LargeMammal,
    ReptileAmphibian,
    Count
};

inline constexpr std::size_t kWildlifeSpeciesCategoryCount =
    static_cast<std::size_t>(WildlifeSpeciesCategory::Count);

inline const char* wildlifeSpeciesCategoryName(WildlifeSpeciesCategory c) {
    switch (c) {
        case WildlifeSpeciesCategory::Herbivore: return "Herbivore";
        case WildlifeSpeciesCategory::Carnivore: return "Carnivore";
        case WildlifeSpeciesCategory::Omnivore: return "Omnivore";
        case WildlifeSpeciesCategory::Insectivore: return "Insectivore";
        case WildlifeSpeciesCategory::Bird: return "Bird";
        case WildlifeSpeciesCategory::SmallMammal: return "Small Mammal";
        case WildlifeSpeciesCategory::LargeMammal: return "Large Mammal";
        case WildlifeSpeciesCategory::ReptileAmphibian:
            return "Reptile/Amphibian";
        default: return "?";
    }
}
