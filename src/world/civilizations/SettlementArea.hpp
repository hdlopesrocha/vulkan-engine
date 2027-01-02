#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Bounded settlement area in world XZ metres. The boundary is an explicit
// simple closed polygon (last vertex implicitly connects to the first); the
// planner never repairs malformed input silently. `seed` is the root seed for
// all named settlement/block/plot/site substreams.
struct SettlementArea {
    std::string id;
    std::string name;
    std::vector<glm::dvec2> boundary;
    uint64_t seed = 1;
    std::string historicalContext;
    std::string character;
    double targetDensityBuildingsPerHectare = 0.0; // 0 = unconstrained/auto

    bool validate(std::string* error = nullptr) const;
    double signedArea() const;
    double area() const;
    bool bounds(glm::dvec2& minOut, glm::dvec2& maxOut) const;
    bool contains(const glm::dvec2& point, bool includeBoundary = true,
                  double toleranceMeters = 1.0e-4) const;

    static double polygonSignedArea(const std::vector<glm::dvec2>& polygon);
    static double distancePointToSegment(const glm::dvec2& point,
                                         const glm::dvec2& a,
                                         const glm::dvec2& b);
    static bool pointInPolygon(const std::vector<glm::dvec2>& polygon,
                               const glm::dvec2& point,
                               bool includeBoundary = true,
                               double toleranceMeters = 1.0e-4);
    static bool polygonIsSimple(const std::vector<glm::dvec2>& polygon,
                                std::string* error = nullptr);

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
