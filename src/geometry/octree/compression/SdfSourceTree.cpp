#include "src/geometry/octree/compression/SdfSourceTree.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <unordered_map>

#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/sdf/core/SDF.hpp"

namespace {

bool cubeContains(const BoundingCube& cube, const glm::vec3& p) {
    const glm::vec3 mn = cube.getMin();
    const float len = cube.getLengthX();
    return p.x >= mn.x && p.y >= mn.y && p.z >= mn.z &&
           p.x <= mn.x + len && p.y <= mn.y + len && p.z <= mn.z + len;
}

void refreshNodeCubesImpl(SdfSourceTree& tree, int32_t index,
                          const BoundingCube& cube, std::vector<uint8_t>& visited) {
    if (index < 0 || static_cast<size_t>(index) >= tree.nodes.size()) return;
    if (visited[static_cast<size_t>(index)]) return;
    visited[static_cast<size_t>(index)] = 1;
    tree.nodeCubes[static_cast<size_t>(index)] = cube;
    const SdfSourceNode& node = tree.nodes[static_cast<size_t>(index)];
    for (int slot = 0; slot < 8; ++slot) {
        const int32_t child = node.children[slot];
        if (child >= 0)
            refreshNodeCubesImpl(tree, child, cube.getChild(slot), visited);
    }
}

float evaluateNode(const SdfSourceTree& tree, int32_t index, const BoundingCube& cube,
                   const glm::vec3& world) {
    if (index < 0 || static_cast<size_t>(index) >= tree.nodes.size()) return INFINITY;
    const SdfSourceNode& node = tree.nodes[static_cast<size_t>(index)];
    for (int slot = 0; slot < 8; ++slot) {
        const int32_t child = node.children[slot];
        if (child < 0) continue;
        const BoundingCube childCube = cube.getChild(slot);
        if (cubeContains(childCube, world)) {
            const glm::vec3 c = childCube.getMin();
            const glm::vec3 cmax = childCube.getMax();
            const bool onBoundary = world.x == c.x || world.y == c.y || world.z == c.z ||
                                    world.x == cmax.x || world.y == cmax.y || world.z == cmax.z;
            if (onBoundary) {
                const float a = evaluateNode(tree, child, childCube, world);
                if (std::isfinite(a)) return a;
            }
            return evaluateNode(tree, child, childCube, world);
        }
    }
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = node.sdf[i];
    return SDF::interpolate(sdf, world, cube);
}

} // namespace

SdfSourceTree SdfSourceTree::fromOctree(const Octree& tree) {
    SdfSourceTree out;
    if (!tree.root || !tree.allocator) return out;
    out.rootCube = BoundingCube(tree.getMin(), tree.getLengthX());
    std::unordered_map<const OctreeNode*, int32_t> ids;
    std::function<int32_t(OctreeNode*)> visit = [&](OctreeNode* node) -> int32_t {
        if (!node) return -1;
        const auto existing = ids.find(node);
        if (existing != ids.end()) return existing->second;
        const int32_t index = static_cast<int32_t>(out.nodes.size());
        ids.emplace(node, index);
        SdfSourceNode snapshot;
        for (int i = 0; i < 8; ++i) snapshot.sdf[i] = node->sdfData()[i];
        snapshot.brushIndex = node->getBrush();
        snapshot.textureType = node->getTextureType();
        snapshot.data = node->getData();
        snapshot.hsv = node->getHSV();
        snapshot.bits = node->bits;
        snapshot.lod = node->lod;
        snapshot.chunkLod = node->chunkLod;
        snapshot.version = node->version;
        out.nodes.push_back(snapshot);
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        node->getChildren(*tree.allocator, children);
        for (int slot = 0; slot < 8; ++slot) {
            const int32_t child = children[slot] ? visit(children[slot]) : -1;
            out.nodes[static_cast<size_t>(index)].children[slot] = child;
        }
        return index;
    };
    out.rootIndex = visit(tree.root);
    out.refreshCubes();
    return out;
}

void SdfSourceTree::refreshCubes() {
    nodeCubes.assign(nodes.size(), BoundingCube());
    if (nodes.empty()) {
        rootIndex = 0;
        return;
    }
    if (rootIndex < 0 || static_cast<size_t>(rootIndex) >= nodes.size()) rootIndex = 0;
    std::vector<uint8_t> visited(nodes.size(), 0);
    refreshNodeCubesImpl(*this, rootIndex, rootCube, visited);
}

float SdfSourceTree::evaluate(const glm::vec3& worldPosition) const {
    if (nodes.empty()) return INFINITY;
    const int32_t root = containsNode(rootIndex) ? rootIndex : 0;
    if (!cubeContains(rootCube, worldPosition)) return INFINITY;
    return evaluateNode(*this, root, rootCube, worldPosition);
}

SdfVolume SdfSourceTree::extractVolume(int32_t nodeIndex, int resolution) const {
    if (!containsNode(nodeIndex) || static_cast<size_t>(nodeIndex) >= nodeCubes.size())
        return SdfVolume();
    return extractVolumeInCube(nodeCubes[static_cast<size_t>(nodeIndex)], resolution);
}

SdfVolume SdfSourceTree::extractVolumeInCube(const BoundingCube& cube,
                                             int resolution) const {
    const int n = std::clamp(resolution, 2, 64);
    SdfVolume volume(n);
    const glm::vec3 mn = cube.getMin();
    const float len = cube.getLengthX();
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const glm::vec3 local(static_cast<float>(x) / static_cast<float>(n - 1),
                                      static_cast<float>(y) / static_cast<float>(n - 1),
                                      static_cast<float>(z) / static_cast<float>(n - 1));
                const glm::vec3 world = mn + local * len;
                volume.at(x, y, z) = evaluate(world);
            }
    return volume;
}

uint64_t SdfSourceTree::subtreeBytes(int32_t nodeIndex) const {
    return static_cast<uint64_t>(subtreeNodeCount(nodeIndex)) * sizeof(SdfSourceNode);
}

uint32_t SdfSourceTree::subtreeNodeCount(int32_t nodeIndex) const {
    if (!containsNode(nodeIndex)) return 0u;
    std::vector<uint8_t> visited(nodes.size(), 0);
    uint32_t count = 0u;
    std::vector<int32_t> stack{nodeIndex};
    while (!stack.empty()) {
        const int32_t i = stack.back();
        stack.pop_back();
        if (!containsNode(i) || visited[static_cast<size_t>(i)]) continue;
        visited[static_cast<size_t>(i)] = 1;
        ++count;
        for (int32_t child : nodes[static_cast<size_t>(i)].children)
            if (child >= 0) stack.push_back(child);
    }
    return count;
}

uint32_t SdfSourceTree::surfaceNodeCount() const {
    uint32_t count = 0u;
    for (const SdfSourceNode& node : nodes)
        if ((node.geometryFlags() & 0x03u) == 0u) ++count;
    return count;
}
