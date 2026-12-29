#pragma once
#include <glm/glm.hpp>

class OctreeNode;

// Paints a node's material assignment. The brush painter receives the octree
// node itself (its current brushIndex / hsv / textureType / data), not a
// surface Vertex — Octree::shape never computes SDF::getPosition /
// getNormalFromPosition for it.
class BrushPainter {
public:
    virtual int paint(const OctreeNode &o) const = 0;
    // Position-aware overload. `Octree::shape` passes the node cube centre so
    // a scene brush can consult georeferenced data (an OSM mask) while the
    // node is being created. Node-only painters keep the default, which
    // forwards to paint(o).
    virtual int paint(const OctreeNode &o, const glm::vec3 &nodeCenter) const;
    virtual glm::vec3 paintHSV(const OctreeNode &o) const;
    // Position-aware HSV overload: `Octree::shape` passes the node cube centre
    // so appearance-only scene tints can be derived from world-space contour
    // coordinates. Node-only painters keep their existing tint.
    virtual glm::vec3 paintHSV(const OctreeNode &o,
                               const glm::vec3 &nodeCenter) const;
};
