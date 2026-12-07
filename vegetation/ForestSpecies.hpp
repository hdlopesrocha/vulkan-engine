#pragma once

#include <string>

// One species entry of a forest configuration. `family` is the tree catalogue
// key (treebiome::Family values are stored as an int so this header stays
// independent of the tree module). `proportion` controls how many of the
// placed trees use it.
struct ForestSpecies {
    std::string name;
    int family = 0;
    float proportion = 1.0f;
    // Multiplies the configuration's scale range for this species.
    float scaleMultiplier = 1.0f;
    // Optional species-specific spacing multiplier (1 = configuration value).
    float spacingMultiplier = 1.0f;
};
