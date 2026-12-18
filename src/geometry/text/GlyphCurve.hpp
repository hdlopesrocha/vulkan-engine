#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// One line/quadratic/cubic segment of a glyph outline. Control points are in
// em units and preserve the font's original vector curves; glyphs are never
// reduced to a bitmap or a triangle mesh.
namespace text {

enum class GlyphCurveType : uint8_t {
    Line = 0,
    Quadratic = 1,
    Cubic = 2
};

struct GlyphCurve {
    GlyphCurveType type = GlyphCurveType::Line;
    glm::vec2 p0{0.0f}; // start point (shared with the previous segment)
    glm::vec2 p1{0.0f}; // line end / quadratic control / cubic control 1
    glm::vec2 p2{0.0f}; // quadratic end / cubic control 2
    glm::vec2 p3{0.0f}; // cubic end

    glm::vec2 pointAt(float t) const;
    glm::vec2 derivativeAt(float t) const;
    glm::vec2 endPoint() const;
    bool isFinite() const;
};

} // namespace text
