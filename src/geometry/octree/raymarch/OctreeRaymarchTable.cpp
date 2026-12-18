#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstring>

void OctreeRaymarchTable::clear() {
    nodes.clear();
    layerRoots.clear();
    layerProceduralBrushes.clear();
    activeProceduralBrushes.clear();
    layerBrushIndices.clear();
    activeBrushIndices.clear();
    incrementalSafe = false;
    layerSignature = 0;
}

void OctreeRaymarchTable::rebuildActiveProceduralBrushes() {
    activeProceduralBrushes.clear();
    for (const auto& layer : layerProceduralBrushes) {
        activeProceduralBrushes.insert(activeProceduralBrushes.end(),
                                       layer.begin(), layer.end());
    }
    std::sort(activeProceduralBrushes.begin(), activeProceduralBrushes.end());
    activeProceduralBrushes.erase(
        std::unique(activeProceduralBrushes.begin(), activeProceduralBrushes.end()),
        activeProceduralBrushes.end());
    activeBrushIndices.clear();
    for (const auto& layer : layerBrushIndices) {
        activeBrushIndices.insert(activeBrushIndices.end(),
                                  layer.begin(), layer.end());
    }
    std::sort(activeBrushIndices.begin(), activeBrushIndices.end());
    activeBrushIndices.erase(
        std::unique(activeBrushIndices.begin(), activeBrushIndices.end()),
        activeBrushIndices.end());
}

uint32_t OctreeRaymarchTable::append(const OctreeRaymarchNode& node) {
    const uint32_t index = static_cast<uint32_t>(nodes.size());
    nodes.push_back(node);
    return index;
}

namespace octree_raymarch {

// Store `child` in `slot` of `parent`'s compact child header.
//
// The builder appends a parent's Surface children consecutively in slot order,
// so a node only needs the first child index (meta.y) and an 8-bit presence
// mask (hsv1.w). The assert below is the contiguity contract: if a child is
// not the next index after the already-stored ones, the layout is corrupt and
// the shader's popcount resolution would address the wrong node.
void setChild(std::vector<OctreeRaymarchNode>& nodes, uint32_t parent, int slot,
              int32_t child) {
    assert(parent < nodes.size());
    assert(slot >= 0 && slot < 8);
    // slot already validated; reading the mask as an exact integer is safe
    // because the builder only ever stores integers 0..255 in hsv1.w.
    uint32_t mask = static_cast<uint32_t>(nodes[parent].hsv1.w + 0.5f);
    if (mask == 0) {
        nodes[parent].meta.y = child;
    } else {
        assert(child == nodes[parent].meta.y + std::popcount(mask));
    }
    mask |= 1u << slot;
    nodes[parent].hsv1.w = static_cast<float>(mask);
}

void setPrunedChild(std::vector<OctreeRaymarchNode>& nodes, uint32_t parent,
                    int slot) {
    assert(parent < nodes.size());
    assert(slot >= 0 && slot < 8);
    nodes[parent].meta.w |=
        static_cast<int32_t>(1u << (OctreeRaymarchTable::PRUNED_CHILD_SHIFT + slot));
}

void setChildType(std::vector<OctreeRaymarchNode>& nodes, uint32_t parent,
                  int slot, uint32_t type) {
    assert(parent < nodes.size());
    assert(slot >= 0 && slot < 8);
    nodes[parent].meta.w |= static_cast<int32_t>(
        (type & 3u) << (OctreeRaymarchTable::CHILD_TYPE_SHIFT + slot * 2));
}

} // namespace octree_raymarch

void OctreeRaymarchTable::setChild(uint32_t parent, int slot, int32_t child) {
    octree_raymarch::setChild(nodes, parent, slot, child);
}

void OctreeRaymarchTable::setPrunedChild(uint32_t parent, int slot) {
    octree_raymarch::setPrunedChild(nodes, parent, slot);
}

void OctreeRaymarchTable::setChildType(uint32_t parent, int slot, uint32_t type) {
    octree_raymarch::setChildType(nodes, parent, slot, type);
}

uint64_t octreeRaymarchTableHash(const OctreeRaymarchTable& table) {
    // FNV-1a over the exact uploaded bytes, consumed 8 bytes at a time (the
    // node record is 96 B and the root entry 48 B, both multiples of 8). The
    // record layouts are std430 mirrors, so a byte-order-independent view is
    // not required: this hash only ever compares tables built by this binary.
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t word) {
        h ^= word;
        h *= 1099511628211ull;
    };
    const auto mixBytes = [&mix](const void* data, size_t bytes) {
        const unsigned char* p = static_cast<const unsigned char*>(data);
        size_t i = 0;
        for (; i + 8 <= bytes; i += 8) {
            uint64_t word = 0;
            std::memcpy(&word, p + i, sizeof(word));
            mix(word);
        }
        for (; i < bytes; ++i) mix(p[i]);
    };
    mix(table.nodes.size());
    mix(table.layerRoots.size());
    if (!table.nodes.empty()) {
        mixBytes(table.nodes.data(), table.nodes.size() * sizeof(OctreeRaymarchNode));
    }
    if (!table.layerRoots.empty()) {
        mixBytes(table.layerRoots.data(),
                 table.layerRoots.size() * sizeof(OctreeRaymarchRoot));
    }
    return h;
}
