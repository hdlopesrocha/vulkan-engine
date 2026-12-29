#include "src/world/scenes/SceneStatistics.hpp"

#include <algorithm>
#include <fstream>
#include <utility>
#include <mutex>
#include <shared_mutex>
#include <unistd.h>

#include "src/geometry/octree/ChildBlock.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/core/memory/MemoryDiagnostics.hpp"
#include "src/world/scenes/Scene.hpp"
#include "src/world/layers/Layer.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/layers/LayerImpostorAtlas.hpp"
#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/trees/foliage/FoliageInstance.hpp"
#include "src/world/trees/TreeHandler.hpp"

namespace {

uint64_t countNodesLocked(OctreeNode* node, OctreeAllocator& allocator) {
    if (!node) return 0;
    uint64_t count = 1;
    if (!node->isLeaf()) {
        OctreeNode* children[8] = {};
        node->getChildren(allocator, children);
        for (OctreeNode* child : children) {
            if (child) count += countNodesLocked(child, allocator);
        }
    }
    return count;
}

const char* rendererName(LayerRendererType renderer) {
    switch (renderer) {
        case LayerRendererType::Solid: return "solid";
        case LayerRendererType::Water: return "water";
        case LayerRendererType::Video: return "video";
        default: return "unknown";
    }
}

}  // namespace

uint64_t SceneStatistics::residentMemoryBytes() {
    std::ifstream in("/proc/self/statm");
    if (!in) return 0;
    uint64_t sizePages = 0, residentPages = 0;
    in >> sizePages >> residentPages;
    if (!in) return 0;
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) return 0;
    return residentPages * static_cast<uint64_t>(pageSize);
}

SceneStatistics SceneStatistics::collect(const Scene& scene) {
    SceneStatistics stats;
    stats.valid = true;
    stats.processMemoryBytes = residentMemoryBytes();
    const size_t layerCount = scene.layerCount();
    stats.layers.reserve(layerCount);
    for (size_t i = 0; i < layerCount; ++i) {
        const Layer* layer = scene.layerAt(i);
        if (!layer) continue;
        SceneLayerStatistics entry;
        entry.id = layer->id();
        entry.name = layer->name();
        entry.renderer = rendererName(layer->renderer());
        entry.enabled = layer->enabled();

        if (layer->hasOctree()) {
            const Octree* octree = layer->octree();
            entry.hasOctree = octree != nullptr;
            if (octree && octree->root && octree->allocator) {
                std::shared_lock<std::shared_mutex> lock(octree->treeMutex);
                const uint64_t nodes =
                    countNodesLocked(octree->root, *octree->allocator);
                const OctreeNodePayloadPoolStats pool =
                    octree->allocator->payloadPoolStats();
                const OctreeMemoryStats memory = octree->memoryStats();
                entry.octreeNodes = nodes;
                // Node headers + interned per-corner payloads + child blocks
                // (one block per internal node).
                const uint64_t internal = nodes > 0 ? nodes - 1 : 0;
                entry.octreeMemoryBytes =
                    nodes * static_cast<uint64_t>(sizeof(OctreeNode)) +
                    pool.uniquePayloads * static_cast<uint64_t>(sizeof(OctreeNodePayload)) +
                    internal * static_cast<uint64_t>(sizeof(ChildBlock));
                entry.octreeReservedBytes = memory.reservedBytes;
                entry.octreeUsedBytes = memory.usedBytes;
                entry.octreePayloadUnique = memory.payloadUnique;
                entry.octreeSharedBytesSaved = memory.payloadSharedBytesSaved;
                entry.octreeBudgetDeniedCount = memory.budgetDeniedCount;
            }
        }

        if (const std::shared_ptr<const LayerImpostor> impostor = layer->impostor()) {
            entry.impostorInstances =
                static_cast<uint64_t>(impostor->instances.size());
            if (impostor->atlasData) {
                const LayerImpostorAtlas& atlas = *impostor->atlasData;
                uint64_t bytes = atlas.atlas.size() + atlas.normalAtlas.size();
                for (const std::vector<uint8_t>& mip : atlas.mips)
                    bytes += mip.size();
                entry.impostorMemoryBytes = bytes;
            }
        }
        if (const std::shared_ptr<const LayerFoliage> foliage = layer->foliage()) {
            entry.foliageTransforms =
                static_cast<uint64_t>(foliage->transforms.size());
            const uint64_t cardCount =
                foliage->cards ? foliage->cards->size() : 0;
            entry.foliageCards = cardCount;
            entry.foliageMemoryBytes =
                foliage->transforms.size() * sizeof(Transformation) +
                cardCount * sizeof(foliage::FoliageInstance);
        }

        stats.octreeNodes += entry.octreeNodes;
        stats.octreeMemoryBytes += entry.octreeMemoryBytes;
        stats.octreeReservedBytes += entry.octreeReservedBytes;
        stats.octreeUsedBytes += entry.octreeUsedBytes;
        stats.octreeSharedBytesSaved += entry.octreeSharedBytesSaved;
        stats.octreeBudgetDeniedCount += entry.octreeBudgetDeniedCount;
        stats.impostorMemoryBytes += entry.impostorMemoryBytes;
        stats.foliageMemoryBytes += entry.foliageMemoryBytes;
        stats.layers.push_back(std::move(entry));
    }
    return stats;
}
