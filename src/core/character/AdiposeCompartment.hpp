#pragma once

#include <string>
#include <vector>

#include "src/core/character/CharacterRegion.hpp"

// One regional subcutaneous adipose compartment: superficial/deep thickness
// factors, fibrous septa organisation, compression response and boundary
// relationships. It drives regional differentiation of the superficial and
// deep subcutaneous layers instead of a uniform fat shell.
struct AdiposeCompartment {
    std::string id;
    std::string displayName;
    CharacterRegion region = CharacterRegion::Thorax;
    bool left = false;
    float superficialFactor = 1.0f;   // relative to FatDistribution baseline
    float deepFactor = 0.45f;
    float septaDensity = 0.50f;       // 0..1 areal septa density
    float septaOrientationDeg = 45.0f;
    float compressionResponse = 0.50f;
    std::string boundaries;
    std::vector<std::string> associatedFascia;

    bool valid() const;
};
