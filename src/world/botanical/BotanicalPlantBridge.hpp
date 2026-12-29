#pragma once

#include "src/world/botanical/BotanicalPlant.hpp"
#include "src/world/botanical/BotanicalSpeciesDefinition.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeSeason.hpp"

// Narrow migration seam between the botanical core and the existing tree
// generation pipeline. With default layer configuration the returned snapshot
// is bit-identical to tree::treeSpecimenParameters(legacySpecies, stage,
// seed, season) so existing vegetation generation/rendering is preserved.
class BotanicalPlantBridge {
public:
    static tree::TreeParameters toTreeParameters(
        const BotanicalPlant& plant,
        const BotanicalSpeciesDefinition& species,
        tree::TreeSeason season = tree::TreeSeason::Summer);
};
