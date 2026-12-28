#pragma once

#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"

// Scene-local deterministic landscape evolution / erosion configuration.
// Disabled by default so the original terrain behavior is preserved exactly.
// Serialized as terrainConfiguration.erosion.
struct ErosionConfig {
    bool enabled = false;
    std::uint32_t seed = 0x45524F53u; // deterministic tie-break/sediment seed
    float resolutionMeters = 64.0f;
    int iterations = 6;

    bool hydraulicErosion = true;
    bool thermalErosion = true;
    bool geologicalWeathering = true;
    bool multiScale = true;
    bool recalculateHydrology = true;

    // Optional regional processing bounds (world XZ); outside the region
    // original terrain is preserved exactly.
    bool regionBoundsEnabled = false;
    float regionMinX = -4096.0f;
    float regionMinZ = -4096.0f;
    float regionMaxX = 4096.0f;
    float regionMaxZ = 4096.0f;

    // Dimensionless strengths / scales.
    float erosionIntensity = 1.0f;
    float simulationScale = 1.0f;
    float hydraulicStrength = 1.0f;
    float thermalStrength = 0.6f;
    float weatheringStrength = 0.5f;
    float sedimentTransportCapacity = 1.0f;
    float depositionStrength = 0.8f;
    float geologicalResistance = 0.65f;
    float slopeStabilityThreshold = 0.85f; // rise/run threshold before thermal transfer
    float maxErosionDepthMeters = 12.0f;
    float maxDepositionHeightMeters = 8.0f;

    // Clamps/repairs numeric fields; idempotent.
    void sanitize();

    // Scene terrainConfiguration `erosion` object codec.
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
