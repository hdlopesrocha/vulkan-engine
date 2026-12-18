#include "src/world/weather/AtmosphericSdfSettings.hpp"

#include <algorithm>
#include <cmath>

namespace {

// Conservative shape-local radius before the 1.25x + 0.01 safety padding.
// Every branch over-estimates the transformed primitive's extent so the
// raymarch can prune whole repetition cells without clipping a shape.
float conservativeRadius(const AtmosphericSdfSettings& s) {
    const glm::vec3 absScale = glm::abs(s.shapeScale);
    const float maxScale = std::max(absScale.x, std::max(absScale.y, absScale.z));
    const int type = std::clamp(s.sdfType, 0, 12);

    switch (type) {
        case 0: // Sphere: unit radius scaled by the largest axis.
            return 1.0f * maxScale;
        case 1: // Box: half-extent diagonal.
            return glm::length(s.shapeScale);
        case 2: // Capsule: segment endpoint reach plus radius, scaled.
            return (std::max(glm::length(s.capsuleA), glm::length(s.capsuleB)) +
                    s.capsuleRadius) * maxScale;
        case 3: // Octahedron
        case 4: // Pyramid
        case 11: // Tetrahedron
            return 1.5f * glm::length(s.shapeScale);
        case 5: // Torus: outer extent from both radii.
            return glm::length(s.torusRadii) * maxScale;
        case 6: // Cone
        case 7: // Cylinder
            return 1.5f * glm::length(s.shapeScale);
        case 8: // Tapered cylinder: radius plus unit half-height reach.
            return (std::max(s.taperedCylinderRadii.x, s.taperedCylinderRadii.y) +
                    1.0f) * maxScale;
        case 9: // Tapered capsule
        case 10: // SVG extrusion / GPU tapered-capsule fallback (same packing)
            return (std::max(glm::length(s.capsuleA), glm::length(s.capsuleB)) +
                    std::max(s.taperedCapsuleRadii.x, s.taperedCapsuleRadii.y)) *
                   maxScale;
        case 12: // Prism: circumradius plus half depth.
            return (s.prismRadius * 1.5f + s.prismHalfDepth) * maxScale;
        default:
            return 2.0f * glm::length(s.shapeScale);
    }
}

} // namespace

float AtmosphericSdfSettings::boundRadius() const {
    const float base = std::max(conservativeRadius(*this), 0.0f);
    // 1.25x margin absorbs rotation/scale corner cases; +0.01 keeps the radius
    // strictly positive even for degenerate inputs.
    return std::max(base * 1.25f + 0.01f, 0.01f);
}
