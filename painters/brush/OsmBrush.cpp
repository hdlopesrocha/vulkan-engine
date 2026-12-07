#include "OsmBrush.hpp"

#include "../../math/BrushMode.hpp"
#include "../../utils/ForestMask.hpp"

OsmBrush::OsmBrush(const ForestMask &mask, int forestMaterial)
    : mask_(mask), forestMaterial_(forestMaterial) {}

int OsmBrush::paint(const OctreeNode &o) const {
    (void)o;
    return LAND_BRUSH_INDEX;
}

int OsmBrush::paint(const OctreeNode &o, const glm::vec3 &nodeCenter) const {
    (void)o;
    if (forestMaterial_ < 0 || !mask_.contains(nodeCenter.x, nodeCenter.z))
        return LAND_BRUSH_INDEX;
    return forestMaterial_;
}

glm::vec3 OsmBrush::paintHSV(const OctreeNode &o) const {
    (void)o;
    return glm::vec3(0.0f, 0.5f, 0.5f);
}
