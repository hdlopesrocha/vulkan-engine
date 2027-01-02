#pragma once

#include <string>

#include <glm/glm.hpp>

// Axis-aligned world-space bounds in double precision. `valid == false`
// represents an empty set (for example the aggregate bounds of an empty
// placement batch) and never participates in root sizing.
struct BuildingWorldBounds {
    glm::dvec3 min{0.0};
    glm::dvec3 max{0.0};
    bool valid = false;

    bool isValid() const { return valid; }
    glm::dvec3 size() const;
    glm::dvec3 center() const;

    bool contains(const glm::dvec3& point) const;
    bool contains(const BuildingWorldBounds& other) const;

    void expand(const glm::dvec3& point);
    void expand(const BuildingWorldBounds& other);

    // Builds validated finite bounds; rejects non-finite coordinates or
    // inverted extents with a descriptive error.
    static bool fromMinMax(const glm::dvec3& min, const glm::dvec3& max,
                           BuildingWorldBounds& out,
                           std::string* error = nullptr);
};
