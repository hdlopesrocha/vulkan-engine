#pragma once

#include <glm/glm.hpp>

#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/HairDomain.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"

// One procedurally generated hair fibre in posed character space. Root/mid/tip
// describe a two-segment smooth curve (root embedded slightly below the skin
// surface, mid/tip outside). Radii are in metres, derived from the shaft
// diameter/taper profile; rootNormal is the local outward anatomical surface
// normal. Pigmentation values are independent of Task 04 skin controls.
struct CharacterHairStrand {
    glm::vec3 root{0.0f};
    glm::vec3 mid{0.0f};
    glm::vec3 tip{0.0f};
    float rootRadius = 0.000035f;
    float midRadius = 0.000025f;
    float tipRadius = 0.000012f;
    glm::vec3 rootNormal{0.0f, 1.0f, 0.0f};
    float curlRadiusMm = 45.0f;
    float waviness = 0.15f;
    float roughness = 0.34f;
    float specularStrength = 0.20f;
    float clumping = 0.28f;
    float asymmetry = 0.22f;
    float eumelanin = 0.72f;
    float pheomelanin = 0.12f;
    float greyWhite = 0.0f;
    float tone = 0.5f;
    HairDomain domain = HairDomain::ScalpVertex;
    CharacterRegion region = CharacterRegion::Head;
    CharacterMaterialStyle material = CharacterMaterialStyle::Hair;
    uint32_t variantRank = 0u;

    bool valid() const;
};
