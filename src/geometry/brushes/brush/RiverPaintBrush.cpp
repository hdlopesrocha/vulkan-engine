#include "src/geometry/brushes/brush/RiverPaintBrush.hpp"

#include <algorithm>

RiverPaintBrush::RiverPaintBrush(const BrushPainter &baseBrush)
    : base_(baseBrush) {}

int RiverPaintBrush::paint(const OctreeNode &o) const {
    return base_.paint(o);
}

int RiverPaintBrush::paint(const OctreeNode &o,
                           const glm::vec3 &nodeCenter) const {
    return base_.paint(o, nodeCenter);
}

glm::vec3 RiverPaintBrush::paintHSV(const OctreeNode &o) const {
    (void)o;
    return markerHsv();
}

glm::vec3 RiverPaintBrush::markerHsv() {
    return glm::vec3(0.0f, kMarkerSaturation, kMarkerValue);
}

bool RiverPaintBrush::isMarkerHsv(const glm::vec3 &hsv) {
    return hsv.x > 360.0f || hsv.y > kValidHsvMax || hsv.z > kValidHsvMax;
}

float RiverPaintBrush::markerMask(const glm::vec3 &hsv) {
    const float sv = std::max(hsv.y, hsv.z);
    return std::clamp((sv - kValidHsvMax) /
                          (kMarkerSaturation - kValidHsvMax),
                      0.0f, 1.0f);
}
