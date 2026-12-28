#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/hydrology/HydrologyLakeClass.hpp"

// Explicit natural depression/lake candidate derived from filled terrain
// routing. The original terrain is never flattened; `waterSurfaceElevation`
// sits slightly below the spill elevation for a non-intersecting static
// surface. `shoreline` is a closed grid-derived boundary ring (first point not
// repeated) used for existing transparent-water prism stamping and debug maps.
struct HydrologyLake {
    std::uint32_t id = 0u;
    std::uint32_t watershedId = 0u;
    std::uint32_t drainageBasinId = 0u;
    std::uint32_t outletCell = 0u;
    std::uint32_t outletSegmentId = 0u;
    HydrologyLakeClass lakeClass = HydrologyLakeClass::Pond;
    bool closedBasin = false;
    glm::vec2 center{0.0f};
    float spillElevation = 0.0f;
    float waterSurfaceElevation = 0.0f;
    float minBedElevation = 0.0f;
    float maxDepthMeters = 0.0f;
    float areaSquareMeters = 0.0f;
    float volumeCubicMeters = 0.0f;
    std::vector<glm::vec2> shoreline;
};
