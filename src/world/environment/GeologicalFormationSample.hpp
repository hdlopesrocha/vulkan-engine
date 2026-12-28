#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/environment/GeologicalFormationClass.hpp"

// Deterministic geological formation metadata sampled at one world XZ point.
// All values are semantic terrain/geology data and are independent of renderer
// material or brush identifiers.
//   formation                 dominant formation class at the point
//   geologicalLayerId         discrete analytic strata layer id (0..15)
//   formationInfluence        [0,1] overall structural/geological influence
//   regionalInfluence         [0,1] broad uplift/basin/valley influence
//   ridgeInfluence            [0,1] structural ridge/crest influence
//   valleyInfluence           [0,1] structural basin/valley influence
//   erosionInfluence          [0,1] approximate erosion-shaped profile influence
//   geologicalOrientation     unit bedding/stratification surface normal
//   refinementBand            active frequency band (0 disabled, 1..4)
struct GeologicalFormationSample {
    GeologicalFormationClass formation = GeologicalFormationClass::Unknown;
    std::uint8_t geologicalLayerId = 0;
    float formationInfluence = 0.0f;
    float regionalInfluence = 0.0f;
    float ridgeInfluence = 0.0f;
    float valleyInfluence = 0.0f;
    float erosionInfluence = 0.0f;
    glm::vec3 geologicalOrientation{0.0f, 1.0f, 0.0f};
    std::uint8_t refinementBand = 0;

    bool operator==(const GeologicalFormationSample&) const = default;
};
