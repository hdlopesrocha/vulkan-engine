#pragma once

#include <array>

#include <glm/glm.hpp>

#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/SkinRegionModifiers.hpp"

// Global skin properties plus per-region modifiers and deformation-driven
// wrinkle mask functions. Wrinkles depend on deterministic rest-space crease
// coordinates and physical drivers (joint bend, expression, fat fold,
// postural strain), never uniform random noise.
class SkinParameters {
public:
    float epidermisThicknessMm = 0.08f;
    float dermisThicknessMm = 1.40f;
    float elasticity = 0.55f;
    float tension = 0.50f;
    float roughness = 0.45f;
    float poreSize = 0.50f;
    float wrinkleDepth = 0.35f;
    float sssStrength = 0.45f;
    float oiliness = 0.35f;
    float melanin = 0.35f;
    std::array<SkinRegionModifiers, kCharacterRegionCount> region;

    SkinParameters();

    void sanitize();
    bool valid() const;

    float regionElasticity(CharacterRegion r) const;
    float regionTension(CharacterRegion r) const;
    float regionRoughness(CharacterRegion r) const;
    float regionPore(CharacterRegion r) const;
    float regionWrinkle(CharacterRegion r) const;
    float regionSss(CharacterRegion r) const;
    float regionOiliness(CharacterRegion r) const;
    float regionMelanin(CharacterRegion r) const;

    // Normalised [0,1] deformation-driven wrinkle mask.
    float wrinkleField(CharacterRegion region, const glm::vec3& restLocal,
                       float jointBendRad, float expressionWeight,
                       float fatThicknessM, float postureStrain) const;
    // Wrinkle indentation depth in metres (negative into skin).
    float wrinkleDepthAt(CharacterRegion region, const glm::vec3& restLocal,
                         float jointBendRad, float expressionWeight,
                         float fatThicknessM, float postureStrain) const;
    float totalThicknessMm(CharacterRegion region) const;
};
