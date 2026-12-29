#pragma once

#include <array>

#include "src/core/io/GeoJsonValue.hpp"

// Scene-local deterministic surface formation / substrate configuration.
// Stage F combines existing environmental geology/soil/exposure, hydrology,
// landscape evolution and climate fields into soil and material-distribution
// hints for ecosystem suitability and debugging. Serialized as
// terrainConfiguration.surfaceFormation. Disabled by default for legacy parity;
// World Genesis enables the stage through its dependency graph.
struct SurfaceFormationConfig {
    bool enabled = false;
    float resolutionMeters = 128.0f;
    float geologyInfluence = 0.70f;
    float erosionInfluence = 0.65f;
    float hydrologyInfluence = 0.65f;
    float climateInfluence = 0.45f;
    float organicMatterRate = 0.50f;
    float alluvialDepositionStrength = 1.0f;
    float rockExposureStrength = 1.0f;
    float soilDepthScale = 1.0f;
    // Presentation-only material-appearance hint (debug/material preview).
    // Excluded from generation stage compatibility hashes so appearance edits
    // do not invalidate ecosystems/terrain.
    std::array<float, 3> materialTint{{0.55f, 0.48f, 0.36f}};

    void sanitize();
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
