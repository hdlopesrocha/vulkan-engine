#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/octree/compression/SdfSourceNode.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

class Octree;

// Vulkan-free tree snapshot of an Octree, used as the source for compression
// and for deterministic CPU reconstruction tests.
class SdfSourceTree {
public:
    std::vector<SdfSourceNode> nodes;
    std::vector<BoundingCube> nodeCubes;
    BoundingCube rootCube;
    int32_t rootIndex = 0;

    bool empty() const { return nodes.empty(); }
    size_t nodeCount() const { return nodes.size(); }
    uint64_t memoryBytes() const {
        return nodes.size() * sizeof(SdfSourceNode) +
               nodeCubes.size() * sizeof(BoundingCube);
    }

    static SdfSourceTree fromOctree(const Octree& tree);
    void refreshCubes();
    float evaluate(const glm::vec3& worldPosition) const;
    SdfVolume extractVolume(int32_t nodeIndex, int resolution) const;
    SdfVolume extractVolumeInCube(const BoundingCube& cube, int resolution) const;
    uint64_t subtreeBytes(int32_t nodeIndex) const;
    uint32_t subtreeNodeCount(int32_t nodeIndex) const;
    uint32_t surfaceNodeCount() const;
    bool containsNode(int32_t nodeIndex) const {
        return nodeIndex >= 0 && static_cast<size_t>(nodeIndex) < nodes.size();
    }
};
