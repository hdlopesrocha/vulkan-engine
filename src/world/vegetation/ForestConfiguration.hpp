#pragma once

#include <string>
#include <vector>

#include "src/world/vegetation/ForestSpecies.hpp"

// Adjustable forest archetype attached to a Material Group (typically Forest
// Floor). There are no fixed presets in the system: sparse/medium/dense/very
// dense below are just starting points users can edit. Placement is
// deterministic per (terrain seed, configuration), so regenerating the same
// terrain reproduces the same forest.
struct ForestConfiguration {
    std::string name;

    // Trees per unit area relative to the group's vegetation density.
    float treeDensity = 0.5f;
    float minSpacing = 6.0f;   // metres
    float maxSpacing = 22.0f;  // metres
    // 0 = uniform scatter, 1 = strong clustering (natural groves).
    float clustering = 0.5f;
    float canopyCoverage = 0.5f;

    // Scale and rotation variation [min,max].
    float scaleMin = 0.8f;
    float scaleMax = 1.3f;
    float rotationVariation = 1.0f;

    // Understory densities, multiplied by the group's vegetation density.
    float bushDensity = 0.5f;
    float groundDensity = 0.7f;
    float grassDensity = 0.4f;
    float forestFloorCoverage = 0.8f;
    // How strongly canopy coverage suppresses grass/ground density.
    float canopyAttenuation = 0.6f;

    // Clearings: probability that a candidate spot is rejected inside a
    // low-potential noise cell, 0 = no clearings.
    float clearingChance = 0.15f;
    float clearingScale = 0.004f;  // 1 / metres

    // Terrain orientation / height gate.
    float minNormalY = 0.60f;
    float maxHeight = 1.0e9f;

    std::vector<ForestSpecies> species;

    // Sum of the positive species proportions (0 when no species).
    [[nodiscard]] float speciesTotal() const;
    // Deterministic species pick for a normalized [0,1) pick.
    [[nodiscard]] int speciesFor(float pick) const;
};

// Starting points, not fixed presets: every field can be edited. Species use
// the treebiome::Family values (0 = Cork, 1 = Eucalyptus, 2 = Pine) stored as
// an int so this header stays independent of the tree module.
ForestConfiguration sparseForestConfiguration();
ForestConfiguration mediumForestConfiguration();
ForestConfiguration denseForestConfiguration();
ForestConfiguration veryDenseForestConfiguration();
