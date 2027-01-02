#include "src/world/civilizations/BuildingWorldBounds.hpp"

#include <cmath>

namespace {

bool finiteVec3(const glm::dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

}  // namespace

glm::dvec3 BuildingWorldBounds::size() const {
    return valid ? max - min : glm::dvec3(0.0);
}

glm::dvec3 BuildingWorldBounds::center() const {
    return valid ? 0.5 * (min + max) : glm::dvec3(0.0);
}

bool BuildingWorldBounds::contains(const glm::dvec3& point) const {
    if (!valid || !finiteVec3(point)) return false;
    return point.x >= min.x && point.y >= min.y && point.z >= min.z &&
           point.x <= max.x && point.y <= max.y && point.z <= max.z;
}

bool BuildingWorldBounds::contains(const BuildingWorldBounds& other) const {
    if (!valid || !other.valid) return false;
    return contains(other.min) && contains(other.max);
}

void BuildingWorldBounds::expand(const glm::dvec3& point) {
    if (!finiteVec3(point)) return;
    if (!valid) {
        min = point;
        max = point;
        valid = true;
        return;
    }
    min = glm::min(min, point);
    max = glm::max(max, point);
}

void BuildingWorldBounds::expand(const BuildingWorldBounds& other) {
    if (!other.valid) return;
    expand(other.min);
    expand(other.max);
}

bool BuildingWorldBounds::fromMinMax(const glm::dvec3& minValue,
                                     const glm::dvec3& maxValue,
                                     BuildingWorldBounds& out,
                                     std::string* error) {
    out = {};
    if (!finiteVec3(minValue) || !finiteVec3(maxValue)) {
        if (error) *error = "world bounds contain non-finite coordinates";
        return false;
    }
    if (minValue.x > maxValue.x || minValue.y > maxValue.y ||
        minValue.z > maxValue.z) {
        if (error) *error = "world bounds min exceeds max";
        return false;
    }
    out.min = minValue;
    out.max = maxValue;
    out.valid = true;
    return true;
}
