#include "src/core/character/AnatomicalPassage.hpp"

#include <cmath>

bool AnatomicalPassage::valid() const {
    if (id.empty() || displayName.empty() || boundaries.empty() ||
        passingStructures.empty())
        return false;
    auto finite = [](const glm::vec3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) &&
               std::isfinite(v.z);
    };
    if (!finite(center) || !finite(axis) || glm::length(axis) < 1.0e-4f)
        return false;
    if (!std::isfinite(radius) || radius <= 0.0f || radius > 0.15f)
        return false;
    if (!std::isfinite(length) || length <= 0.0f || length > 0.40f)
        return false;
    return true;
}
