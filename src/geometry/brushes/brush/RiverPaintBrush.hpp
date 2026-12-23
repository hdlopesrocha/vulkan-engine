#pragma once

#include <glm/glm.hpp>

#include "src/core/math/BrushPainter.hpp"

// River surface painter for opaque terrain.
//
// Rivers are no longer stamped as transparent water SDF ribbons: the OSM
// centreline is painted into the opaque terrain octree with
// PaintSignedDistanceOperation (material/HSV only, geometry unchanged). This
// brush delegates the material index to the scene terrain brush (LisbonBrush /
// MadeiraBrush / LandBrush), so the underlying woodland or LandBrush
// classification is preserved, and writes a reserved HSV marker that
// shaders/includes/octree/RiverSurface.glsl detects to composite the flowing
// procedural water texture on top of the terrain shading.
//
// Marker isolation: authored HSV values use H in [0, 360] and S/V in [0, 1]
// (neutral is (0, 0.5, 0.5)); the marker stores S = V = 4, far outside any
// valid authored tint. Partial interpolation across an octree-cell border
// yields S/V in (1, 4], which RiverPaintBrush::markerMask maps smoothly to
// the river edge mask and RiverPaintBrush::isMarkerHsv detects so the shading
// hook can consume the marker instead of applying it as a colour tint.
class RiverPaintBrush : public BrushPainter {
public:
    static constexpr float kMarkerSaturation = 4.0f;
    static constexpr float kMarkerValue = 4.0f;
    static constexpr float kValidHsvMax = 1.0f;

    // `baseBrush` keeps the terrain material classification: the position-aware
    // paint overload delegates to it at the node cube centre.
    explicit RiverPaintBrush(const BrushPainter &baseBrush);

    int paint(const OctreeNode &o) const override;
    int paint(const OctreeNode &o, const glm::vec3 &nodeCenter) const override;
    glm::vec3 paintHSV(const OctreeNode &o) const override;

    // Reserved marker HSV written by paintHSV(); mirrored by
    // shaders/includes/octree/RiverSurface.glsl RIVER_SURFACE_HSV_MARKER.
    static glm::vec3 markerHsv();
    // True for any HSV contaminated by the marker (including interpolated
    // border vertices). Valid authored tints never trigger it.
    static bool isMarkerHsv(const glm::vec3 &hsv);
    // Smooth 0..1 river mask derived from the marker saturation/value.
    static float markerMask(const glm::vec3 &hsv);

private:
    const BrushPainter &base_;
};
