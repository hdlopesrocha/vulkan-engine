#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/hydrology/HydrologyLakeStatus.hpp"

// Dynamic lake/basin record evolved from an existing HydrologyLake or created
// by a river cutoff (oxbow lake). Water level, sediment filling, shoreline
// cells/area/volume and lake/wetland/drained status evolve deterministically.
struct HydrologyLakeState {
    std::uint32_t id = 0u;
    std::uint32_t sourceHydrologyLakeId = 0u;
    std::uint32_t watershedId = 0u;
    std::uint32_t outletCell = 0xffffffffu;
    HydrologyLakeStatus status = HydrologyLakeStatus::Lake;
    glm::vec2 center{0.0f};
    float waterLevel = 0.0f;
    float spillElevation = 0.0f;
    float bedElevation = 0.0f;
    float maxDepthMeters = 0.0f;
    float areaSquareMeters = 0.0f;
    float volumeCubicMeters = 0.0f;
    float sedimentThicknessMeters = 0.0f;
    float inflow = 0.0f;
    float outflow = 0.0f;
    float initialWaterLevel = 0.0f;
    float initialAreaSquareMeters = 0.0f;
    float initialVolumeCubicMeters = 0.0f;
    float shorelineMigrationMeters = 0.0f;
    bool closedBasin = false;
    bool oxbow = false;
    std::string sourceLabel;
    std::vector<glm::vec2> shoreline;
    std::vector<std::uint32_t> cells;
};
