#pragma once

#include <array>

#include <glm/glm.hpp>

#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/SkinPigmentation.hpp"
#include "src/core/character/SkinRegionModifiers.hpp"

// Global skin properties plus per-region modifiers and deformation-driven
// wrinkle mask functions. Wrinkles depend on deterministic rest-space crease
// coordinates and physical drivers (joint bend, expression, fat fold,
// postural strain, skin tension), never uniform random noise.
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
    // Legacy scalar melanin (kept for schema-1..3 compatibility and legacy
    // mode). The explicit pigmentation block below is authoritative only when
    // pigmentation.useChromophoreModel is true.
    float melanin = 0.35f;
    SkinPigmentation pigmentation;

    // Procedural detail controls. All are normalised [0,1] and combine with
    // per-region modifiers through the region*() getters below.
    float poreFrequency = 0.50f;
    float poreIntensity = 0.55f;
    float microNormalStrength = 0.55f;
    float fineDetailScale = 0.50f;
    float macroColourVariation = 0.45f;
    float follicleIntensity = 0.40f;
    float freckleIntensity = 0.25f;
    // Task 13 epidermal stratum / dermal fraction / appendage density controls.
    float stratumBasaleFraction = 0.13f;
    float stratumSpinosumFraction = 0.42f;
    float stratumGranulosumFraction = 0.10f;
    float stratumCorneumFraction = 0.35f;
    float lucidumThicknessMm = 0.012f;
    float papillaryDermisFraction = 0.25f;
    float hairFollicleDensity = 0.55f;
    float sebaceousGlandDensity = 0.45f;
    float eccrineGlandDensity = 0.55f;
    float apocrineGlandDensity = 0.22f;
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
    float regionPoreFrequency(CharacterRegion r) const;
    float regionPoreIntensity(CharacterRegion r) const;
    float regionMicroNormal(CharacterRegion r) const;
    float regionFineDetail(CharacterRegion r) const;
    float regionMacroColour(CharacterRegion r) const;
    float regionFollicle(CharacterRegion r) const;
    float regionFreckle(CharacterRegion r) const;
    float regionThicknessScale(CharacterRegion r) const;

    // Effective regional chromophore controls for the dermatological model.
    // Eumelanin/pheomelanin include the legacy regional melanin modifier so
    // existing regional melanin edits remain consistent; all are clamped to
    // [0, 1.5] like the other effective region getters.
    bool usesChromophoreModel() const {
        return pigmentation.useChromophoreModel;
    }
    float regionEumelanin(CharacterRegion r) const;
    float regionPheomelanin(CharacterRegion r) const;
    float regionOxyHaemoglobin(CharacterRegion r) const;
    float regionDeoxyHaemoglobin(CharacterRegion r) const;
    float regionCarotenoid(CharacterRegion r) const;

    // Normalised [0,1] deformation-driven wrinkle mask.
    float wrinkleField(CharacterRegion region, const glm::vec3& restLocal,
                       float jointBendRad, float expressionWeight,
                       float fatThicknessM, float postureStrain) const;
    // Wrinkle indentation depth in metres (negative into skin).
    float wrinkleDepthAt(CharacterRegion region, const glm::vec3& restLocal,
                         float jointBendRad, float expressionWeight,
                         float fatThicknessM, float postureStrain) const;
    float totalThicknessMm(CharacterRegion region) const;
    // 0 basale, 1 spinosum, 2 granulosum, 3 lucidum, 4 corneum.
    float stratumThicknessMm(CharacterRegion region, uint32_t stratum) const;
    float papillaryDermisMm(CharacterRegion region) const;
    float reticularDermisMm(CharacterRegion region) const;
};
