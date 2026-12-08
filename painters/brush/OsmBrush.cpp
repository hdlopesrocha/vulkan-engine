#include "OsmBrush.hpp"

#include "../../math/BrushMode.hpp"
#include "../../utils/ForestMask.hpp"
#include "../../utils/WaterMask.hpp"

OsmBrush::OsmBrush(const ForestMask &mask, int forestMaterial,
                   const WaterMask *waterMask, int waterMaterial)
    : mask_(mask),
      forestMaterial_(forestMaterial),
      waterMask_(waterMask),
      waterMaterial_(waterMaterial) {}

int OsmBrush::paint(const OctreeNode &o) const {
    (void)o;
    return LAND_BRUSH_INDEX;
}

int OsmBrush::paint(const OctreeNode &o, const glm::vec3 &nodeCenter) const {
    (void)o;
    if (waterMask_ != nullptr && waterMaterial_ >= 0 &&
        waterMask_->contains(nodeCenter.x, nodeCenter.z))
        return waterMaterial_;
    if (forestMaterial_ < 0 || !mask_.contains(nodeCenter.x, nodeCenter.z))
        return LAND_BRUSH_INDEX;
    return forestMaterial_;
}

glm::vec3 OsmBrush::paintHSV(const OctreeNode &o) const {
    (void)o;
    return glm::vec3(0.0f, 0.5f, 0.5f);
}
