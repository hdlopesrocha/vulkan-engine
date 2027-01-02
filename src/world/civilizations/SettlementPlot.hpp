#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/SettlementLayoutDiagnostic.hpp"
#include "src/world/civilizations/SettlementTerrainSuitability.hpp"

// One deterministic plot derived from a block/front. `buildableRegion` is the
// conservative plot polygon inset by street, side and rear setbacks; a
// building footprint must fit inside it. Unallocated block/frontage remainder
// is reported on the parent block, never stretched into an invalid plot.
struct SettlementPlot {
    std::string id;
    std::string blockId;
    std::string areaId;
    uint64_t seed = 1;
    std::vector<glm::dvec2> boundary;
    std::string frontageId;
    uint64_t roadFeatureId = 0;
    int roadSide = 0;
    double frontArcStartMeters = 0.0;
    double frontArcEndMeters = 0.0;
    double frontageLengthMeters = 0.0;
    double depthMeters = 0.0;
    double areaSquareMeters = 0.0;
    glm::dvec2 frontTangent{1.0, 0.0};
    glm::dvec2 frontOutward{0.0, 1.0};
    double frontSetbackMeters = 0.0;
    double sideSetbackMeters = 0.0;
    double rearSetbackMeters = 0.0;
    std::vector<glm::dvec2> buildableRegion;
    double buildableAreaSquareMeters = 0.0;
    SettlementTerrainSuitability terrainSuitability;
    std::string assignedSiteId;
    std::vector<SettlementLayoutDiagnostic> diagnostics;

    geojson::Value toJson() const;
};
