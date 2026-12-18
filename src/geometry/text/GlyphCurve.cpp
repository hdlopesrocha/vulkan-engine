#include "src/geometry/text/GlyphCurve.hpp"

#include <cmath>

namespace text {

glm::vec2 GlyphCurve::pointAt(float t) const {
    const float u = 1.0f - t;
    switch (type) {
        case GlyphCurveType::Line:
            return p0 * u + p1 * t;
        case GlyphCurveType::Quadratic:
            return p0 * (u * u) + p1 * (2.0f * u * t) + p2 * (t * t);
        case GlyphCurveType::Cubic:
            return p0 * (u * u * u) + p1 * (3.0f * u * u * t) +
                   p2 * (3.0f * u * t * t) + p3 * (t * t * t);
    }
    return p0;
}

glm::vec2 GlyphCurve::derivativeAt(float t) const {
    const float u = 1.0f - t;
    switch (type) {
        case GlyphCurveType::Line:
            return p1 - p0;
        case GlyphCurveType::Quadratic:
            return (p1 - p0) * (2.0f * u) + (p2 - p1) * (2.0f * t);
        case GlyphCurveType::Cubic:
            return (p1 - p0) * (3.0f * u * u) + (p2 - p1) * (6.0f * u * t) +
                   (p3 - p2) * (3.0f * t * t);
    }
    return glm::vec2(0.0f);
}

glm::vec2 GlyphCurve::endPoint() const {
    switch (type) {
        case GlyphCurveType::Line:
            return p1;
        case GlyphCurveType::Quadratic:
            return p2;
        case GlyphCurveType::Cubic:
            return p3;
    }
    return p0;
}

bool GlyphCurve::isFinite() const {
    const auto finite = [](const glm::vec2& v) {
        return std::isfinite(v.x) && std::isfinite(v.y);
    };
    return finite(p0) && finite(p1) && finite(p2) && finite(p3);
}

} // namespace text
