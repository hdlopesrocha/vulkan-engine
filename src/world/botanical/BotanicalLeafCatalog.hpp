#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalLeafProfile.hpp"

// Immutable procedural leaf morphology catalogue for the representative tree
// species. Profiles are keyed by stable botanical slug and legacy
// TreeSpeciesId; colours/seasonal defaults reuse the existing species foliage
// profile where available.
class BotanicalLeafCatalog {
public:
    static std::span<const BotanicalLeafProfile> profiles();
    static const BotanicalLeafProfile* find(std::string_view id);
    static const BotanicalLeafProfile* findByLegacySpecies(
        tree::TreeSpeciesId species);
    static const BotanicalLeafProfile& profileFor(std::string_view id);
    static const BotanicalLeafProfile& profileForLegacy(
        tree::TreeSpeciesId species);
    static bool validateAll(std::string* error = nullptr);
};
