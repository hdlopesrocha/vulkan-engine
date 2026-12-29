#include "src/core/math/BrushPainter.hpp"

int BrushPainter::paint(const OctreeNode& o, const glm::vec3& nodeCenter) const {
    (void)nodeCenter;
    return paint(o);
}

glm::vec3 BrushPainter::paintHSV(const OctreeNode& o) const {
    (void)o;
    return glm::vec3(0.0f, 0.5f, 0.5f);
}

glm::vec3 BrushPainter::paintHSV(const OctreeNode& o,
                                 const glm::vec3& nodeCenter) const {
    (void)nodeCenter;
    return paintHSV(o);
}
