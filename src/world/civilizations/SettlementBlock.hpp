#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/SettlementLayoutDiagnostic.hpp"

// Deterministic settlement block derived from supplied boundaries or actual
// road frontage strips. `openEnded` records that the block is a roadside strip
// without claimed road enclosure (no fake closing roads are invented).
struct SettlementBlock {
    std::string id;
    std::string areaId;
    std::vector<glm::dvec2> boundary;
    bool openEnded = false;
    uint64_t seed = 1;
    std::vector<std::string> plotIds;
    std::vector<std::string> streetFrontRefs;
    glm::dvec2 boundsMin{0.0};
    glm::dvec2 boundsMax{0.0};
    double areaSquareMeters = 0.0;
    double unallocatedFrontageMeters = 0.0;
    double unallocatedAreaSquareMeters = 0.0;
    std::vector<SettlementLayoutDiagnostic> diagnostics;

    geojson::Value toJson() const;
};
