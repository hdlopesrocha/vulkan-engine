#pragma once

#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/environment/GeologicalFormationConfig.hpp"

// Scene-local configuration for the environmental field and optional Phase 2
// geological formation layer.
// `enabled` controls whether OpenWorldTerrain builds a field for the scene;
// a directly constructed EnvironmentalField is usable regardless of `enabled`.
// All thresholds are deterministic heuristics with documented units; see
// docs/reports/geological_environmental_fields_implementation.tex.
struct EnvironmentFieldConfig {
    bool enabled = false;
    std::uint32_t seed = 0x5F1B0A21u;

    // Central finite-difference step used for slope/normal/curvature, metres.
    float sampleStepMeters = 16.0f;

    // Geological classification thresholds (upward-facing normal Y component).
    float exposedRockNormalY = 0.84f;
    float soilNormalY = 0.94f;
    float maxSoilDepthMeters = 2.5f;

    // Elevation bands above the terrain water level, metres.
    float sandBandMeters = 8.0f;
    float gravelBandMeters = 3.0f;
    float alluvialBandMeters = 14.0f;

    // Curvature scale used to normalize ridge/valley scores, 1/m.
    float curvatureReferencePerMeter = 0.002f;

    // Analytic bedding coordinate used for deterministic lithology/hardness.
    // Bedding dips downward along the azimuth direction (+X toward +Z).
    float beddingDipDegrees = 0.0f;
    float beddingAzimuthDegrees = 0.0f;
    float strataThicknessMeters = 24.0f;

    // Optional exact-point sample cache (0 disables caching).
    std::uint32_t cacheCapacity = 0u;

    // Optional geological terrain formation + multi-scale refinement layer.
    // Disabled by default; shares the analytic bedding/seed settings above.
    GeologicalFormationConfig formation;

    // Clamps/repairs invalid numeric values; idempotent.
    void sanitize();

    // Scene terrainConfiguration `environmentField` object codec.
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
