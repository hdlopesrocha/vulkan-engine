#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/SettlementLayoutDiagnostic.hpp"
#include "src/world/linear/LinearFeatureType.hpp"

// One usable road-side frontage interval extracted from the actual
// LinearFeatureNetwork by deterministic arc-length sampling. `side` is +1 for
// the curve's right lateral/outward direction and -1 for its left side. The
// sample arrays follow the exact road-arc positions; `sampleFrontPoints` are
// offset from the road centreline by road half-width + shoulder +
// roadShoulderClearanceMeters (never on the road surface/shoulder).
struct SettlementStreetFront {
    std::string id;
    std::size_t roadFeatureIndex = 0;
    uint64_t roadFeatureId = 0;
    LinearFeatureType roadType = LinearFeatureType::SecondaryRoad;
    int side = 1;
    double startArcMeters = 0.0;
    double endArcMeters = 0.0;
    double availableFrontageLengthMeters = 0.0;
    glm::dvec2 startPoint{0.0};
    glm::dvec2 endPoint{0.0};
    glm::dvec2 tangent{1.0, 0.0};
    glm::dvec2 outward{0.0, 1.0};
    double roadWidthMeters = 0.0;
    double shoulderWidthMeters = 0.0;
    double roadClearanceMeters = 0.0;
    std::vector<double> sampleArcMeters;
    std::vector<glm::dvec2> sampleFrontPoints;
    std::vector<glm::dvec2> sampleTangents;
    std::vector<glm::dvec2> sampleOutwards;
    std::vector<double> sampleWidths;
    std::vector<double> sampleShoulders;
    std::vector<double> sampleClearances;
    std::vector<SettlementLayoutDiagnostic> diagnostics;

    geojson::Value toJson() const;
};
