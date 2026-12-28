#pragma once

#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"

// Scene-local environmental vegetation distribution configuration. Disabled by
// default so every existing scene keeps its original material-driven
// vegetation behavior exactly. The `.vkscene` codec stores it as the
// `terrainConfiguration.vegetationDensity` object.
struct VegetationDensityConfig {
    bool enabled = false;
    std::uint32_t seed = 0x5EEDBEEFu;

    // Overall density scales in [0,2]. Global multiplies every profile; forest
    // scales tree/small-tree/shrub layers; grass scales grass/ground-cover.
    float globalDensity = 1.0f;
    float forestDensity = 1.0f;
    float grassDensity = 1.0f;

    // Spatial patch coherence [0,1] and broad patch wavelength scale, metres.
    float clustering = 0.55f;
    float forestPatchScaleMeters = 256.0f;

    // Continuous suitability influence strengths in [0,1]. 0 removes a factor
    // (leaving neutral 1); 1 applies the profile's full suitability.
    float environmentalInfluence = 1.0f;
    float geologicalInfluence = 1.0f;
    float slopeInfluence = 1.0f;
    float moistureInfluence = 1.0f;
    float elevationInfluence = 1.0f;

    // Optional minimum spacing override, metres. 0 uses the profile spacing.
    float minimumSpacingMeters = 0.0f;

    // Vegetation LOD hand-off distance, metres. This is a renderer/scene LOD
    // control; it never changes density-field or placement results.
    float lodDistanceMeters = 512.0f;

    // Bit i selects the i-th profile in the catalog passed to the density
    // field. Defaults to all profiles enabled.
    std::uint32_t enabledProfileMask = 0xFFFFFFFFu;

    // Clamps/repairs invalid numeric values; idempotent.
    void sanitize();

    // Scene terrainConfiguration `vegetationDensity` object codec.
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
