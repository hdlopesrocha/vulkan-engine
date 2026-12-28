#pragma once

#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/hydrology/HydrologyDepressionMode.hpp"
#include "src/world/hydrology/HydrologyFlowAlgorithm.hpp"

// Scene-local terrain-aware hydrology configuration. Disabled by default so
// existing terrain, water rendering, vegetation and linear features are
// unchanged. Serialized as terrainConfiguration.hydrology.
struct HydrologyConfig {
    bool enabled = false;
    // Deterministic seed for stable watershed/lake/segment identifiers.
    std::uint32_t seed = 0x48594452u;
    // Regular world-space hydrology grid step in metres.
    float resolutionMeters = 32.0f;
    HydrologyFlowAlgorithm flowAlgorithm = HydrologyFlowAlgorithm::D8;
    HydrologyDepressionMode depressionMode =
        HydrologyDepressionMode::PreserveBasins;
    // MFD slope partition exponent p in weight = slope^p.
    float flowExponent = 4.0f;

    // Channel initiation and network thresholds.
    float minChannelContributingAreaMeters2 = 300000.0f;
    // Fraction of the minimum channel area at which steep/concave headwater
    // initiation may begin (0.01..1).
    float headwaterThreshold = 0.35f;

    // River width model: width = clamp(minWidth + scale*headwaterWidth *
    // pow(max(A/minChannelArea,1), growth), minWidth, maxWidth), with a
    // local multiplicative widening near confluences.
    float riverWidthScale = 1.0f;
    float riverWidthGrowth = 0.5f;
    float headwaterWidthMeters = 4.0f;
    float minRiverWidthMeters = 3.0f;
    float maxRiverWidthMeters = 80.0f;
    float confluenceWidening = 0.25f;

    // Lake identification sensitivity [0,1]: higher values lower minimum
    // depression area/depth thresholds.
    float lakeSensitivity = 0.5f;
    // Wetland suitability sensitivity [0,1].
    float wetlandSensitivity = 0.5f;
    // Exponential falloff distance for water proximity / moisture influence.
    float moistureInfluenceDistance = 200.0f;
    // Geological modulation of runoff, channel initiation and erosion/wetland
    // fields [0,1]; 0 gives neutral geology.
    float geologicalInfluenceStrength = 0.6f;
    // Erosion/sediment influence field strength [0,1] (fields only; no terrain
    // modification is performed in this phase).
    float erosionInfluenceStrength = 0.5f;
    // Cells at or within this height above water level are treated as base
    // water/ocean (not natural lakes).
    float coastalMarginMeters = 0.5f;

    // Existing-water integration toggles: painted river overlay into the
    // opaque terrain and transparent lake prisms into the existing water layer.
    bool paintRivers = true;
    bool stampLakes = true;
    std::uint32_t maxRenderedLakes = 24u;
    std::uint32_t maxPaintedRiverSegments = 256u;

    // Clamps/repairs numeric fields; idempotent.
    void sanitize();

    // Scene terrainConfiguration `hydrology` object codec.
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
