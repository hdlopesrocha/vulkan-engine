#pragma once

#include <glm/glm.hpp>

#include "src/core/math/BrushPainter.hpp"
#include "src/geometry/sdf/types/ContourRainbowConfig.hpp"

// Position-aware material painter that writes a per-node HSV hue delta derived
// from a periodic rounded-rectangle contour coordinate. With
// quantizeToLattice enabled it snaps each node to its finite-repetition cell
// centre, so a repeated prop (e.g. one canonical stadium seat) receives one
// constant tint per repeated instance without allocating per-seat geometry or
// materials. The hue mapping is shared with the impostor instance tint path
// through ContourRainbow.
class ContourRainbowBrushPainter : public BrushPainter {
public:
    ContourRainbowBrushPainter(int brush, ContourRainbowConfig config);

    int paint(const OctreeNode& o) const override;
    int paint(const OctreeNode& o, const glm::vec3& nodeCenter) const override;
    glm::vec3 paintHSV(const OctreeNode& o) const override;
    glm::vec3 paintHSV(const OctreeNode& o,
                       const glm::vec3& nodeCenter) const override;

    const ContourRainbowConfig& config() const { return config_; }

private:
    int brush_;
    ContourRainbowConfig config_;
};
