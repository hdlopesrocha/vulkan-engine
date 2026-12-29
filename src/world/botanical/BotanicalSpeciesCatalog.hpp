#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalSpeciesDefinition.hpp"

// Immutable built-in botanical species catalogue. Starts with the seven
// Mediterranean species required by the first botanical-core milestone; each
// definition links to the existing tree::TreeSpeciesProfile for morphology,
// seasonal behaviour and variation instead of duplicating that data.
class BotanicalSpeciesCatalog {
public:
    static std::span<const BotanicalSpeciesDefinition> species();
    static const BotanicalSpeciesDefinition* findById(std::string_view id);
    static const BotanicalSpeciesDefinition* findByScientificName(
        std::string_view scientificName);
    static const BotanicalSpeciesDefinition* findByLegacySpecies(
        tree::TreeSpeciesId species);
    static bool validateAll(std::string* error = nullptr);
};
