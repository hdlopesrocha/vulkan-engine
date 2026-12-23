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
// (neutral is (0, 0.5, 0.5)); the marker stores H = -720 (negative, outside
// the valid hue range) and S = V = 4 (outside the valid S/V range). Because a
// linear blend of neutral with the marker stays negative-hued for ANY positive
// marker weight, RiverPaintBrush::isMarkerHsv detects every interpolated
// octree-cell border vertex (no tint fringe leaks past the hook), and
// RiverPaintBrush::markerMask maps the blend linearly to the river edge mask.
class RiverPaintBrush : public BrushPainter {
public:
    static constexpr float kMarkerHueSpan = 720.0f;
    static constexpr float kMarkerHue = -kMarkerHueSpan;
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
