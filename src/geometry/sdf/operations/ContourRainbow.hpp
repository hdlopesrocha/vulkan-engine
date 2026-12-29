#pragma once

#include <glm/glm.hpp>

#include "src/geometry/sdf/types/ContourRainbowConfig.hpp"

// Reusable periodic rounded-rectangle contour parameterization and rainbow
// appearance mapping. `normalizedPosition` follows the same clockwise ordering
// as the stadium contour helper: +Z straight side left-to-right, corner to +X,
// +X side top-to-bottom, and so on, returning a continuous periodic s in
// [0,1). Coordinates are projected onto the reference contour independent of
// any radial row offset, so matching circumferential positions receive the
// same hue across tiers.
class ContourRainbow {
public:
    static float contourLength(const ContourRainbowConfig& config);
    static float normalizedPosition(const ContourRainbowConfig& config,
                                    const glm::vec2& worldXZ);
    static float hueDegrees(const ContourRainbowConfig& config,
                            const glm::vec2& worldXZ);
    // Snap a world-space position to the nearest finite-repetition cell centre
    // (returns the input unchanged when quantizeToLattice is false).
    static glm::vec2 snappedContourPoint(const ContourRainbowConfig& config,
                                         const glm::vec3& worldPosition);
    // HSV tint delta for the octree SDF brush painter.
    static glm::vec3 brushHsvTint(const ContourRainbowConfig& config,
                                  const glm::vec3& worldPosition);
    // RGB instance tint for the shared impostor path.
    static glm::vec3 impostorTint(const ContourRainbowConfig& config,
                                  const glm::vec3& worldPosition);
    static glm::vec3 hsvToRgb(float hueDegrees, float saturation, float value);
    static float rgbHueDegrees(const glm::vec3& rgb);
};
