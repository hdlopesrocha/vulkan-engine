#include "src/geometry/octree/raymarch/progressive/ProgressiveTableParity.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

namespace {

struct RootSortKey {
    std::int32_t layerId;
    std::uint32_t kind;
    glm::vec4 surfaceMin;
    glm::vec4 surfaceMax;
    std::size_t originalIndex;
};

bool rootLess(const RootSortKey& a, const RootSortKey& b) {
    if (a.layerId != b.layerId) return a.layerId < b.layerId;
    if (a.kind != b.kind) return a.kind < b.kind;
    const float amin[4] = {a.surfaceMin.x, a.surfaceMin.y, a.surfaceMin.z,
                           a.surfaceMin.w};
    const float bmin[4] = {b.surfaceMin.x, b.surfaceMin.y, b.surfaceMin.z,
                           b.surfaceMin.w};
    for (int i = 0; i < 4; ++i) {
        if (amin[i] != bmin[i]) return amin[i] < bmin[i];
    }
    const float amax[4] = {a.surfaceMax.x, a.surfaceMax.y, a.surfaceMax.z,
                           a.surfaceMax.w};
    const float bmax[4] = {b.surfaceMax.x, b.surfaceMax.y, b.surfaceMax.z,
                           b.surfaceMax.w};
    for (int i = 0; i < 4; ++i) {
        if (amax[i] != bmax[i]) return amax[i] < bmax[i];
    }
    return a.originalIndex < b.originalIndex;
}

bool sameNodeBytes(const OctreeRaymarchNode& a, const OctreeRaymarchNode& b) {
    return std::memcmp(&a, &b, sizeof(OctreeRaymarchNode)) == 0;
}

bool sameRootBytes(const OctreeRaymarchRoot& a, const OctreeRaymarchRoot& b) {
    return std::memcmp(&a, &b, sizeof(OctreeRaymarchRoot)) == 0;
}

}  // namespace

bool ProgressiveTableParity::normalize(const OctreeRaymarchTable& input,
                                       OctreeRaymarchTable& out) {
    out.clear();
    if (input.layerRoots.size() != input.layerProceduralBrushes.size() ||
        input.layerRoots.size() != input.layerBrushIndices.size())
        return false;

    std::vector<RootSortKey> keys;
    keys.reserve(input.layerRoots.size());
    for (std::size_t i = 0; i < input.layerRoots.size(); ++i) {
        const OctreeRaymarchRoot& root = input.layerRoots[i];
        keys.push_back(RootSortKey{root.layerId, root.kind, root.surfaceMin,
                                   root.surfaceMax, i});
    }
    std::sort(keys.begin(), keys.end(), rootLess);

    const std::size_t nodeCount = input.nodes.size();
    std::vector<std::uint8_t> visited(nodeCount, 0u);
    std::size_t totalVisited = 0u;
    struct Pending {
        std::size_t oldIndex;
        std::size_t newIndex;
    };
    std::vector<Pending> queue;
    bool valid = true;

    for (const RootSortKey& key : keys) {
        const OctreeRaymarchRoot& oldRoot = input.layerRoots[key.originalIndex];
        if (oldRoot.nodeIndex >= nodeCount) {
            valid = false;
            break;
        }
        if (visited[oldRoot.nodeIndex]) {
            valid = false;
            break;
        }
        const std::size_t rootNewIndex = out.nodes.size();
        queue.clear();
        visited[oldRoot.nodeIndex] = 1u;
        ++totalVisited;
        OctreeRaymarchNode rootRecord = input.nodes[oldRoot.nodeIndex];
        rootRecord.meta.y = 0;
        out.nodes.push_back(rootRecord);
        queue.push_back(Pending{oldRoot.nodeIndex, rootNewIndex});

        for (std::size_t q = 0; q < queue.size() && valid; ++q) {
            const Pending current = queue[q];
            const OctreeRaymarchNode& oldNode = input.nodes[current.oldIndex];
            const float maskFloat = oldNode.hsv1.w + 0.5f;
            // hsv1.w is an integer 0..255; after +0.5 a full 8-child mask
            // (255) is 255.5 and must still be accepted here.
            if (!std::isfinite(maskFloat) || maskFloat < 0.0f ||
                maskFloat > 255.5f) {
                valid = false;
                break;
            }
            const std::uint32_t mask = static_cast<std::uint32_t>(maskFloat);
            if (mask == 0u) {
                out.nodes[current.newIndex].meta.y = 0;
                continue;
            }
            const std::int32_t oldBase = oldNode.meta.y;
            if (oldBase < 0) {
                valid = false;
                break;
            }
            const std::size_t childBaseNew = out.nodes.size();
            out.nodes[current.newIndex].meta.y =
                static_cast<std::int32_t>(childBaseNew);
            std::uint32_t below = 0u;
            for (int slot = 0; slot < 8 && valid; ++slot) {
                if ((mask & (1u << slot)) == 0u) continue;
                const std::uint64_t oldChild64 =
                    static_cast<std::uint64_t>(oldBase) + below;
                if (oldChild64 >= nodeCount) {
                    valid = false;
                    break;
                }
                const std::size_t oldChild =
                    static_cast<std::size_t>(oldChild64);
                if (visited[oldChild]) {
                    valid = false;
                    break;
                }
                visited[oldChild] = 1u;
                ++totalVisited;
                OctreeRaymarchNode childRecord = input.nodes[oldChild];
                childRecord.meta.y = 0;
                const std::size_t childNewIndex = out.nodes.size();
                out.nodes.push_back(childRecord);
                queue.push_back(Pending{oldChild, childNewIndex});
                ++below;
            }
            if (!valid) break;
        }
        if (!valid) break;
        OctreeRaymarchRoot newRoot = oldRoot;
        newRoot.nodeIndex = static_cast<std::uint32_t>(rootNewIndex);
        out.layerRoots.push_back(newRoot);
        out.layerProceduralBrushes.push_back(
            input.layerProceduralBrushes[key.originalIndex]);
        out.layerBrushIndices.push_back(
            input.layerBrushIndices[key.originalIndex]);
    }
    if (!valid || totalVisited != nodeCount) {
        out.clear();
        return false;
    }
    out.rebuildActiveProceduralBrushes();
    out.version = 0u;
    out.incrementalSafe = false;
    out.layerSignature = 0u;
    return true;
}

ProgressiveTableParityResult ProgressiveTableParity::compare(
    const OctreeRaymarchTable& progressive,
    const OctreeRaymarchTable& baseline) {
    ProgressiveTableParityResult result;
    OctreeRaymarchTable normalizedProgressive;
    OctreeRaymarchTable normalizedBaseline;
    const bool progressiveValid =
        normalize(progressive, normalizedProgressive);
    const bool baselineValid = normalize(baseline, normalizedBaseline);
    result.structureValid = progressiveValid && baselineValid;
    if (!result.structureValid) {
        result.equal = false;
        return result;
    }
    result.comparedNodes = std::max(normalizedProgressive.nodes.size(),
                                    normalizedBaseline.nodes.size());
    result.comparedRoots = std::max(normalizedProgressive.layerRoots.size(),
                                    normalizedBaseline.layerRoots.size());
    const std::size_t minNodes =
        std::min(normalizedProgressive.nodes.size(),
                 normalizedBaseline.nodes.size());
    for (std::size_t i = 0; i < minNodes; ++i) {
        if (!sameNodeBytes(normalizedProgressive.nodes[i],
                           normalizedBaseline.nodes[i]))
            ++result.mismatchedNodes;
    }
    result.mismatchedNodes +=
        result.comparedNodes - minNodes;
    const std::size_t minRoots =
        std::min(normalizedProgressive.layerRoots.size(),
                 normalizedBaseline.layerRoots.size());
    for (std::size_t i = 0; i < minRoots; ++i) {
        if (!sameRootBytes(normalizedProgressive.layerRoots[i],
                           normalizedBaseline.layerRoots[i]))
            ++result.mismatchedRoots;
    }
    result.mismatchedRoots += result.comparedRoots - minRoots;
    result.brushMetadataEqual =
        normalizedProgressive.layerProceduralBrushes ==
            normalizedBaseline.layerProceduralBrushes &&
        normalizedProgressive.layerBrushIndices ==
            normalizedBaseline.layerBrushIndices &&
        normalizedProgressive.activeProceduralBrushes ==
            normalizedBaseline.activeProceduralBrushes &&
        normalizedProgressive.activeBrushIndices ==
            normalizedBaseline.activeBrushIndices;
    result.equal = normalizedProgressive.nodes.size() ==
                       normalizedBaseline.nodes.size() &&
                   normalizedProgressive.layerRoots.size() ==
                       normalizedBaseline.layerRoots.size() &&
                   result.mismatchedNodes == 0u &&
                   result.mismatchedRoots == 0u &&
                   result.brushMetadataEqual;
    return result;
}
