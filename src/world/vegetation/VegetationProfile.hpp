#pragma once

#include <array>
#include <cstddef>
#include <string>

#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/GeologicalFormationClass.hpp"
#include "src/world/environment/SoilClass.hpp"
#include "src/world/vegetation/VegetationLayer.hpp"

// Data-driven ecological suitability profile for one vegetation type. All
// environmental preferences are continuous functions over sampled/derived
// fields from the scene-local EnvironmentalField; no renderer or material id
// is referenced. Categorical geology/soil/formation arrays are compatibility
// weights in [0,1], not binary exclusions.
struct VegetationProfile {
    std::string id;
    std::string displayName;
    VegetationLayer layer = VegetationLayer::Grass;
    // treebiome::Family index (stored as int to keep this module independent of
    // the tree module); -1 for non-tree layers.
    int treeFamily = -1;

    // Elevation above the local water level, metres. Smooth ramps rise from
    // min -> preferredMin and fall from preferredMax -> max.
    float minElevationMeters = -1000.0f;
    float preferredMinElevationMeters = 0.0f;
    float preferredMaxElevationMeters = 1000.0f;
    float maxElevationMeters = 3000.0f;

    // Slope preference (rise/run, unsigned) and tolerance in slope units.
    // The bell reaches 1 at preferredSlope with compact smooth support.
    float preferredSlope = 0.25f;
    float slopeTolerance = 1.10f;

    // Static terrain moisture preference and tolerance.
    float moisturePreference = 0.50f;
    float moistureTolerance = 0.90f;

    // Derived water proximity in [0,1] (exponential height falloff) preference
    // and tolerance.
    float waterProximityPreference = 0.55f;
    float waterProximityTolerance = 1.20f;

    // Exposed-rock fraction preference/tolerance.
    float rockExposurePreference = 0.10f;
    float rockExposureTolerance = 0.65f;

    // Soil depth preference/tolerance, metres.
    float soilDepthPreference = 1.50f;
    float soilDepthTolerance = 3.00f;

    // Curvature-derived ridge (+) / valley (-) position preference in [-1,1].
    float ridgeValleyPreference = 0.0f;
    float ridgeValleyTolerance = 1.30f;

    // Steepest-descent aspect preference in radians and angular tolerance.
    // aspectWeight 0 disables the factor; built-ins use it sparingly because
    // no live sun/wind simulation exists in Phase 1/2 fields.
    float preferredAspectRadians = 0.0f;
    float aspectToleranceRadians = 3.14159265f;
    float aspectWeight = 0.0f;

    // Analytic layer hardness preference/tolerance (1 = resistant rock).
    float rockHardnessPreference = 0.50f;
    float rockHardnessTolerance = 0.80f;

    // Compatibility weights in [0,1] for the discrete EnvironmentalField
    // classification channels. Continuous factors above smooth the result.
    std::array<float, static_cast<std::size_t>(GeologicalClass::Count)>
        geologicalClassWeights{{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}};
    std::array<float, static_cast<std::size_t>(SoilClass::Count)>
        soilClassWeights{{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f}};
    std::array<float,
               static_cast<std::size_t>(GeologicalFormationClass::Count)>
        formationClassWeights{{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                               1.0f}};

    // Phase 8 spatial climate preferences (used only when the shared
    // EnvironmentalField has an attached ClimateField; broad defaults keep
    // unattached behavior exact). Temperature in degrees Celsius, precipitation
    // preference/tolerance in [0,1] over 0..2500 mm/year, exposure in [0,1].
    float temperaturePreferenceC = 12.0f;
    float temperatureToleranceC = 28.0f;
    float precipitationPreference = 0.55f;
    float precipitationTolerance = 0.80f;
    float windExposurePreference = 0.50f;
    float windExposureTolerance = 1.00f;
    float snowTolerance = 0.65f;
    float climateInfluence = 0.65f;

    // Density scaling and spatial clustering controls.
    float baseDensity = 0.50f;
    float maxDensity = 1.00f;
    float minSpacing = 2.0f;
    float clustering = 0.50f;
    float preferredScaleMeters = 160.0f;

    // Clamps/repairs numeric inputs; idempotent.
    void sanitize();
};
