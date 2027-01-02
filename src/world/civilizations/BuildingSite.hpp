#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/BuildingGenerationResult.hpp"
#include "src/world/civilizations/BuildingPlacement.hpp"
#include "src/world/civilizations/BuildingPlacementTransform.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/civilizations/BuildingWorldBounds.hpp"
#include "src/world/civilizations/SettlementLayoutDiagnostic.hpp"
#include "src/world/civilizations/SettlementTerrainSuitability.hpp"

// One settlement building site: requested A1 building context, stable seed,
// street-facing world transform, actual generated footprint, terrain
// suitability, setbacks/clearances, full recorded BuildingGenerationResult and
// the resulting A2 BuildingPlacement (when accepted). Failed or landscape-only
// requests record diagnostics and `hasPlacement == false`; they never silently
// fall back to a house.
struct BuildingSite {
    std::string id;
    std::string plotId;
    std::string blockId;
    std::string areaId;
    BuildingRequest request;
    BuildingPlacementTransform transform;
    glm::dvec2 footprintCenter{0.0};
    std::vector<glm::dvec2> footprintPolygon;
    BuildingWorldBounds footprintBounds;
    std::string frontageId;
    uint64_t roadFeatureId = 0;
    int roadSide = 0;
    double frontArcStartMeters = 0.0;
    double frontArcEndMeters = 0.0;
    glm::dvec2 frontTangent{1.0, 0.0};
    glm::dvec2 frontOutward{0.0, 1.0};
    SettlementTerrainSuitability terrainSuitability;
    double frontSetbackMeters = 0.0;
    double sideSetbackMeters = 0.0;
    double rearSetbackMeters = 0.0;
    double roadShoulderClearanceMeters = 0.0;
    double minBuildingSeparationMeters = 0.0;
    double requestedFootprintWidthMeters = 0.0;
    double requestedFootprintDepthMeters = 0.0;
    BuildingGenerationResult generation;
    BuildingPlacement placement;
    bool hasPlacement = false;
    std::vector<SettlementLayoutDiagnostic> diagnostics;

    geojson::Value toJson() const;
};
