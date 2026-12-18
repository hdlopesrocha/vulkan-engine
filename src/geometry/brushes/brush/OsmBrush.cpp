#include "src/geometry/brushes/brush/OsmBrush.hpp"

#include <cstdint>
#include <cstring>

#include "src/core/types/BrushMode.hpp"
#include "src/geometry/geodata/ForestMask.hpp"

namespace {

// FNV-1a over the three centre coordinates. The node centre is a pure function
// of the octree cell, so the same cell always paints the same group member and
// a rebuild (or a second brush pass) cannot flip the terrain material.
uint32_t hashCenter(const glm::vec3 &center) {
    uint32_t hash = 2166136261u;
    const float values[3] = {center.x, center.y, center.z};
    for (float value : values) {
        uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        hash = (hash ^ bits) * 16777619u;
    }
    return hash;
}

}  // namespace

OsmBrush::OsmBrush(const ForestMask &mask, int forestMaterial)
    : mask_(mask) {
    if (forestMaterial >= 0) forestMaterials_.push_back(forestMaterial);
}

OsmBrush::OsmBrush(const ForestMask &mask, std::span<const int> forestMaterials)
    : mask_(mask) {
    for (int material : forestMaterials) {
        if (material >= 0) forestMaterials_.push_back(material);
    }
}

int OsmBrush::paint(const OctreeNode &o) const {
    (void)o;
    return LAND_BRUSH_INDEX;
}

int OsmBrush::paint(const OctreeNode &o, const glm::vec3 &nodeCenter) const {
    (void)o;
    if (forestMaterials_.empty() ||
        !mask_.contains(nodeCenter.x, nodeCenter.z)) {
        return LAND_BRUSH_INDEX;
    }
    if (forestMaterials_.size() == 1) return forestMaterials_.front();
    const size_t pick = hashCenter(nodeCenter) % forestMaterials_.size();
    return forestMaterials_[pick];
}

glm::vec3 OsmBrush::paintHSV(const OctreeNode &o) const {
    (void)o;
    return glm::vec3(0.0f, 0.5f, 0.5f);
}
