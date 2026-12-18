#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/world/vegetation/VegetationType.hpp"

// One configurable material-to-vegetation rule. The rule is data: nothing in
// the distribution code knows individual material names, only group ids and
// these parameters.
struct VegetationRule {
    VegetationType type = VegetationType::Grass;
    // Species / catalogue key consumed by the spawner (tree family or plant
    // preset). Empty = the type's default.
    std::string species;
    // Relative density at full material contribution (0 disables the rule).
    float density = 0.0f;
    // Minimum group contribution before this rule starts (smoothstep lower
    // edge). 0 = participates as soon as the group appears.
    float minContribution = 0.03f;
    // Curve applied to the group contribution: 1 = linear, >1 = needs a
    // dominant material, <1 = survives small mixes.
    float transitionSharpness = 1.0f;
    // Terrain orientation gate on the surface normal's Y component.
    float minSlope = 0.0f;
    float maxSlope = 1.0f;
    // World-height gate (metres).
    float minHeight = -1.0e9f;
    float maxHeight = 1.0e9f;
    // Linear tint blended into the spawned vegetation.
    glm::vec3 tint = glm::vec3(1.0f);
    // How strongly the terrain texture albedo drives the vegetation colour.
    float colourInfluence = 0.35f;
};
