#include "src/geometry/brushes/brush/ContourRainbowBrushPainter.hpp"

#include "src/geometry/sdf/operations/ContourRainbow.hpp"

ContourRainbowBrushPainter::ContourRainbowBrushPainter(
    int brush, ContourRainbowConfig config)
    : brush_(brush), config_(config) {}

int ContourRainbowBrushPainter::paint(const OctreeNode& o) const {
    (void)o;
    return brush_;
}

int ContourRainbowBrushPainter::paint(const OctreeNode& o,
                                      const glm::vec3& nodeCenter) const {
    (void)o;
    (void)nodeCenter;
    return brush_;
}

glm::vec3 ContourRainbowBrushPainter::paintHSV(const OctreeNode& o) const {
    (void)o;
    return ContourRainbow::brushHsvTint(config_, glm::vec3(0.0f));
}

glm::vec3 ContourRainbowBrushPainter::paintHSV(
    const OctreeNode& o, const glm::vec3& nodeCenter) const {
    (void)o;
    return ContourRainbow::brushHsvTint(config_, nodeCenter);
}
