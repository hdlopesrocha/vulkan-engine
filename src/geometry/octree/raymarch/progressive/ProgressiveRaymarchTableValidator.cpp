#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchTableValidator.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <string>
#include <vector>

namespace {

void fail(ProgressiveRaymarchTableValidationResult& result,
          ProgressiveRaymarchTableValidationStatus status,
          const std::string& message, std::uint32_t node = 0u,
          std::int32_t slot = -1, std::int32_t root = -1) {
    result.status = status;
    result.valid = false;
    result.message = message;
    result.failingNode = node;
    result.failingSlot = slot;
    result.failingRoot = root;
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool validSdfValue(float value) {
    return !std::isnan(value) && !(std::isinf(value) && value < 0.0f);
}

bool validSdfRecord(const OctreeRaymarchNode& node) {
    const float values[8] = {
        node.sdf0.x, node.sdf0.y, node.sdf0.z, node.sdf0.w,
        node.sdf1.x, node.sdf1.y, node.sdf1.z, node.sdf1.w};
    for (float value : values) {
        if (!validSdfValue(value)) return false;
    }
    return std::isfinite(node.cubeMinSize.x) &&
           std::isfinite(node.cubeMinSize.y) &&
           std::isfinite(node.cubeMinSize.z) &&
           std::isfinite(node.cubeMinSize.w) && node.cubeMinSize.w > 0.0f;
}

glm::vec3 expectedChildMin(const OctreeRaymarchNode& parent, int slot) {
    const float half = parent.cubeMinSize.w * 0.5f;
    glm::vec3 childMin = glm::vec3(parent.cubeMinSize);
    if ((slot & 4) != 0) childMin.x += half;
    if ((slot & 2) != 0) childMin.y += half;
    if ((slot & 1) != 0) childMin.z += half;
    return childMin;
}

bool sameCube(const OctreeRaymarchNode& child,
              const OctreeRaymarchNode& parent, int slot) {
    const glm::vec3 expectedMin = expectedChildMin(parent, slot);
    const float expectedSize = parent.cubeMinSize.w * 0.5f;
    return std::fabs(child.cubeMinSize.x - expectedMin.x) <=
               1.0e-5f * std::max(1.0f, expectedSize) &&
           std::fabs(child.cubeMinSize.y - expectedMin.y) <=
               1.0e-5f * std::max(1.0f, expectedSize) &&
           std::fabs(child.cubeMinSize.z - expectedMin.z) <=
               1.0e-5f * std::max(1.0f, expectedSize) &&
           std::fabs(child.cubeMinSize.w - expectedSize) <=
               1.0e-5f * std::max(1.0f, expectedSize);
}

}  // namespace

ProgressiveRaymarchTableValidationResult ProgressiveRaymarchTableValidator::validate(
    const OctreeRaymarchTable& table, std::uint32_t maxRoots,
    std::uint32_t maxStackDepth) {
    ProgressiveRaymarchTableValidationResult result;
    result.nodeCount = static_cast<std::uint32_t>(table.nodes.size());
    result.rootCount = static_cast<std::uint32_t>(table.layerRoots.size());
    if (table.nodes.empty() || table.layerRoots.empty()) {
        fail(result, ProgressiveRaymarchTableValidationStatus::EmptyTable,
             "table nodes/roots empty");
        return result;
    }
    if (table.nodes.size() > std::numeric_limits<std::uint32_t>::max() ||
        table.layerRoots.size() > std::numeric_limits<std::uint32_t>::max()) {
        fail(result, ProgressiveRaymarchTableValidationStatus::TooManyRoots,
             "table count exceeds 32-bit GPU indexing");
        return result;
    }
    if (table.layerRoots.size() > maxRoots) {
        fail(result, ProgressiveRaymarchTableValidationStatus::TooManyRoots,
             "root count exceeds shader RM_MAX_ROOTS");
        return result;
    }
    if (table.layerProceduralBrushes.size() != table.layerRoots.size() ||
        table.layerBrushIndices.size() != table.layerRoots.size()) {
        fail(result, ProgressiveRaymarchTableValidationStatus::InvalidRootKind,
             "layer host provenance count does not match roots");
        return result;
    }
    std::vector<std::uint8_t> visited(table.nodes.size(), 0u);
    struct Pending {
        std::uint32_t node;
        std::uint32_t depth;
    };
    std::deque<Pending> queue;
    for (std::size_t r = 0u; r < table.layerRoots.size(); ++r) {
        const OctreeRaymarchRoot& root = table.layerRoots[r];
        if (root.kind > 1u) {
            fail(result, ProgressiveRaymarchTableValidationStatus::InvalidRootKind,
                 "root kind is not solid(0)/water(1)", 0u, -1,
                 static_cast<std::int32_t>(r));
            return result;
        }
        if (root.nodeIndex >= table.nodes.size()) {
            fail(result,
                 ProgressiveRaymarchTableValidationStatus::RootIndexOutOfRange,
                 "root node index outside published node table", root.nodeIndex,
                 -1, static_cast<std::int32_t>(r));
            return result;
        }
        if (visited[root.nodeIndex]) {
            fail(result,
                 ProgressiveRaymarchTableValidationStatus::SharedOrCyclicNode,
                 "root node is shared or cyclic", root.nodeIndex, -1,
                 static_cast<std::int32_t>(r));
            return result;
        }
        if (!finiteVec3(glm::vec3(root.surfaceMin)) ||
            !finiteVec3(glm::vec3(root.surfaceMax))) {
            fail(result, ProgressiveRaymarchTableValidationStatus::NonFiniteNode,
                 "root surface bounds are non-finite", root.nodeIndex, -1,
                 static_cast<std::int32_t>(r));
            return result;
        }
        visited[root.nodeIndex] = 1u;
        queue.push_back({root.nodeIndex, 0u});
    }
    while (!queue.empty()) {
        const Pending current = queue.front();
        queue.pop_front();
        if (current.depth > maxStackDepth) {
            fail(result, ProgressiveRaymarchTableValidationStatus::DepthExceeded,
                 "node depth exceeds shader traversal stack", current.node);
            return result;
        }
        ++result.reachableNodes;
        result.maxDepth = std::max(result.maxDepth, current.depth);
        const OctreeRaymarchNode& node = table.nodes[current.node];
        if (!validSdfRecord(node)) {
            fail(result, ProgressiveRaymarchTableValidationStatus::NonFiniteNode,
                 "node SDF/cube values are non-finite", current.node);
            return result;
        }
        const float maskFloat = node.hsv1.w + 0.5f;
        if (!std::isfinite(node.hsv1.w) || node.hsv1.w < -0.5f ||
            node.hsv1.w > 255.5f ||
            std::fabs(node.hsv1.w - std::floor(node.hsv1.w + 0.5f)) > 1.0e-3f) {
            fail(result, ProgressiveRaymarchTableValidationStatus::InvalidChildMask,
                 "node child mask is not an exact 8-bit integer", current.node);
            return result;
        }
        const std::uint32_t mask =
            static_cast<std::uint32_t>(std::floor(maskFloat));
        if (mask > 255u) {
            fail(result, ProgressiveRaymarchTableValidationStatus::InvalidChildMask,
                 "node child mask has bits outside 8 slots", current.node);
            return result;
        }
        const std::uint32_t flags = static_cast<std::uint32_t>(node.meta.w);
        if ((flags & ProgressiveRaymarchShaderContract::kFlagLeaf) != 0u &&
            mask != 0u) {
            fail(result, ProgressiveRaymarchTableValidationStatus::LeafWithChildren,
                 "leaf node has stored child mask", current.node);
            return result;
        }
        const std::int32_t base = node.meta.y;
        if (mask != 0u &&
            (base < 0 ||
             static_cast<std::uint64_t>(base) + std::popcount(mask) >
                 table.nodes.size())) {
            fail(result, ProgressiveRaymarchTableValidationStatus::InvalidChildBase,
                 "child base/count outside node table", current.node);
            return result;
        }
        std::uint32_t below = 0u;
        for (int slot = 0; slot < 8; ++slot) {
            const std::uint32_t bit = 1u << slot;
            const bool stored = (mask & bit) != 0u;
            const bool pruned =
                (flags &
                 (1u << (ProgressiveRaymarchShaderContract::kPrunedChildShift +
                         static_cast<std::uint32_t>(slot)))) != 0u;
            const std::uint32_t type =
                (flags >>
                 (ProgressiveRaymarchShaderContract::kChildTypeShift +
                  static_cast<std::uint32_t>(slot) * 2u)) &
                3u;
            if (stored) {
                if (pruned) {
                    fail(result,
                         ProgressiveRaymarchTableValidationStatus::InvalidPrunedMask,
                         "stored surface child also marked pruned", current.node,
                         slot);
                    return result;
                }
                const std::uint32_t childIndex =
                    static_cast<std::uint32_t>(base) + below;
                ++below;
                if (childIndex >= table.nodes.size()) {
                    fail(result,
                         ProgressiveRaymarchTableValidationStatus::ChildOutOfRange,
                         "stored child index outside node table", current.node,
                         slot);
                    return result;
                }
                if (visited[childIndex]) {
                    fail(result,
                         ProgressiveRaymarchTableValidationStatus::SharedOrCyclicNode,
                         "stored child is shared or cyclic", current.node, slot);
                    return result;
                }
                const OctreeRaymarchNode& child = table.nodes[childIndex];
                if (!sameCube(child, node, slot)) {
                    fail(result,
                         ProgressiveRaymarchTableValidationStatus::InvalidChildCube,
                         "stored child cube is not the dyadic child of parent",
                         current.node, slot);
                    return result;
                }
                if (type != ProgressiveRaymarchShaderContract::kTypeEmpty &&
                    type != ProgressiveRaymarchShaderContract::kTypeSurface) {
                    fail(result,
                         ProgressiveRaymarchTableValidationStatus::InvalidChildType,
                         "stored surface child has non-surface type bits",
                         current.node, slot);
                    return result;
                }
                visited[childIndex] = 1u;
                ++result.surfaceChildLinks;
                queue.push_back({childIndex, current.depth + 1u});
                continue;
            }
            if (pruned) {
                if (type == ProgressiveRaymarchShaderContract::kTypeSolid ||
                    type == ProgressiveRaymarchShaderContract::kTypeSurface ||
                    type == 3u) {
                    fail(result,
                         ProgressiveRaymarchTableValidationStatus::InvalidChildType,
                         "pruned fallback child has invalid type bits",
                         current.node, slot);
                    return result;
                }
                ++result.prunedChildSlots;
                continue;
            }
            if (type == ProgressiveRaymarchShaderContract::kTypeEmpty ||
                type == ProgressiveRaymarchShaderContract::kTypeSolid) {
                ++result.nonSurfaceChildSlots;
                continue;
            }
            fail(result, ProgressiveRaymarchTableValidationStatus::InvalidChildType,
                 "absent child without pruned fallback has invalid type bits",
                 current.node, slot);
            return result;
        }
    }
    if (result.reachableNodes != table.nodes.size()) {
        fail(result, ProgressiveRaymarchTableValidationStatus::UnreachableNode,
             "table contains nodes unreachable from any published root");
        return result;
    }
    result.status = ProgressiveRaymarchTableValidationStatus::Ok;
    result.valid = true;
    result.message.clear();
    return result;
}
