#pragma once

#include "src/core/io/GeoJsonValue.hpp"

// Scene-local, deterministic geological formation and multi-scale refinement
// controls. The formation model is a bake-time layer over the selected Classic
// fBM or Fibonacci Curves terrain; it is disabled by default and never changes
// generator parameters or the terrain SDF contract.
struct GeologicalFormationConfig {
    bool enabled = false;

    // Overall multiplier applied to vertical formation displacement.
    float intensity = 1.0f;
    // Broad regional structural wavelength, metres.
    float regionalStructureScaleMeters = 4096.0f;
    // Strength of broad mountain systems / uplift belts.
    float mountainFormationStrength = 1.0f;
    // [0,1] ridge crest definition: 0 broad, 1 sharp irregular crests.
    float ridgeDefinition = 0.65f;
    // Strength of broad basins and valleys.
    float valleyFormationStrength = 0.85f;
    // [0,1] influence of layered strata terraces/cliffs and differential shape.
    float geologicalLayerInfluence = 0.7f;
    // [0,1] amplitude of the fine rock/fracture/channel surface band.
    float fineDetailIntensity = 0.4f;
    // Active geological frequency bands (1 regional .. 4 fine surface).
    int refinementLevel = 4;
    // Upper limit on active high-frequency bands (LOD/detail budget cap).
    int lodDetailLimit = 4;
    // Bake-time bi-Lipschitz horizontal base-coordinate warp, metres.
    float horizontalDisplacementMeters = 32.0f;

    // Clamps/repairs numeric values; idempotent.
    void sanitize();

    // Number of active scale bands: 0 when disabled, otherwise
    // min(refinementLevel, lodDetailLimit) in [1, 4].
    int effectiveRefinementLevel() const;

    // Scene terrainConfiguration `environmentField.geologicalFormation` codec.
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
