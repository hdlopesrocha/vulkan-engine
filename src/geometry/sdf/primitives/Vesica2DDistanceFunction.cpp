#include "src/geometry/sdf/primitives/Vesica2DDistanceFunction.hpp"

#include <algorithm>
#include <cmath>

Vesica2DDistanceFunction::Vesica2DDistanceFunction(float radius, float offset)
    : m_radius(std::max(std::abs(radius), 1.0e-4f)),
      m_offset(std::clamp(offset, 0.0f, 0.999f * std::max(std::abs(radius), 1.0e-4f))) {}

float Vesica2DDistanceFunction::distance(const glm::vec2 &p) const {
    const glm::vec2 q = glm::abs(p);
    const float r = m_radius;
    const float d = m_offset;
    const float b = std::sqrt(std::max(r * r - d * d, 0.0f));

    // Above the lens corner the closest feature is the top vertex (0, b);
    // otherwise it is the circle centered at (-d, 0).
    if ((q.y - b) * d > q.x * b) {
        return glm::length(q - glm::vec2(0.0f, b));
    }
    return glm::length(q - glm::vec2(-d, 0.0f)) - r;
}

float Vesica2DDistanceFunction::maxRadius() const {
    // The whole lens lies inside the circle of radius r around the origin.
    return m_radius;
}

float Vesica2DDistanceFunction::radius() const {
    return m_radius;
}

float Vesica2DDistanceFunction::offset() const {
    return m_offset;
}
