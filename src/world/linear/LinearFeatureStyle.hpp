#pragma once

#include "src/world/linear/LinearFeatureSurface.hpp"
#include "src/world/linear/LinearFeatureType.hpp"

// Effective road/path cross-section, vertical profile and terrain-adaptation
// controls. One style is shared by every linear feature implementation; road
// and path types differ only by data presets/edits.
struct LinearFeatureStyle {
    // Road/path core width and shoulder width in metres.
    float width = 6.0f;
    float shoulderWidth = 1.5f;
    float shoulderOutwardSlope = 0.02f;
    // Runout slope ratio (horizontal metres per vertical metre) for cut and
    // fill transitions beyond the shoulder.
    float cutRunPerRise = 1.5f;
    float fillRunPerRise = 2.0f;

    // Longitudinal engineering constraints.
    float maxGrade = 0.10f;
    float maxCutDepth = 2.5f;
    float maxFillHeight = 2.0f;
    // Vertical profile sampling and smoothing passes.
    float profileStepMeters = 4.0f;
    int profileSmoothPasses = 2;

    // Cross-section crown/camber (fraction), optional superelevation banking
    // response to horizontal curvature [0,1] and maximum additional crossfall.
    float camber = 0.02f;
    float banking = 0.0f;
    float maxBankingCrossfall = 0.06f;

    // Overall strength of terrain geometry modification [0,1].
    float terrainAdaptation = 1.0f;
    bool modifyTerrain = true;

    // Vegetation exclusion along the curved feature, metres beyond the
    // shoulder plus a smooth falloff band.
    bool clearVegetation = true;
    float vegetationClearanceMeters = 3.0f;
    float vegetationFalloffMeters = 4.0f;

    // Material transition/paint controls.
    LinearFeatureSurface surface = LinearFeatureSurface::Asphalt;
    float paintMarginMeters = 1.0f;

    // Clamps/repairs numeric values; idempotent.
    void sanitize();
};

// Built-in starting-point style for each feature type. Values are editable and
// are not treated as fixed presets by geometry or renderer code.
LinearFeatureStyle defaultLinearFeatureStyle(LinearFeatureType type);
