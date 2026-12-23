#pragma once

#include <string>

#include "src/world/trees/TreeSeason.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

namespace tree {

// One species x development-stage entry of the Tree Lab validation catalogue.
// Paths are relative to the asset root (assets/...).
struct TreeValidationEntry {
    TreeSpeciesId species = TreeSpeciesId::CorkOak;
    TreeAgeStage ageStage = TreeAgeStage::Mature;
    TreeSeason season = TreeSeason::Summer;
    std::string speciesSlug;
    std::string treeType;
    std::string layerName;
    std::string treePath;
    std::string foliagePath;
    std::string modelPath;
    float worldHeight = 10.0f;
    int seed = 42;
};

} // namespace tree
