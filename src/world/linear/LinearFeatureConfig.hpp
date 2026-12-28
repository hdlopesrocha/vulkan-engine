#pragma once

#include <cstdint>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/linear/LinearFeature.hpp"
#include "src/world/linear/LinearRouteRequest.hpp"

// Scene-local linear feature network configuration. Disabled by default so all
// existing terrain, paint, vegetation and rendering behavior is unchanged.
// Serialized as terrainConfiguration.linearFeatures.
struct LinearFeatureConfig {
    bool enabled = false;
    bool terrainModificationEnabled = true;
    bool vegetationClearanceEnabled = true;
    // Final conservative TerrainColumnGrid resolution for modified terrain
    // (min with the scene terrain step); paint tile for road surface material.
    float terrainGridStepMeters = 8.0f;
    float paintTileMeters = 4.0f;
    std::uint32_t seed = 0x4C465452u;
    std::vector<LinearFeature> features;
    std::vector<LinearRouteRequest> routeRequests;

    // Clamps/repairs values, resolves styles/types and assigns stable unique
    // ids for features/requests missing one; idempotent.
    void sanitize();

    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
