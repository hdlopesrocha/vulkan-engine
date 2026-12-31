#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "src/geometry/octree/raymarch/OctreeRaymarchRoot.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"

// Audited production raymarch GPU table ABI. Task F never invents a second
// record layout: node records stay 96 B (6 x vec4) and root records 48 B
// (4 x 4 B + 2 x vec4), matching the existing std430 shader declarations.
struct ProgressiveGpuAbi {
    static constexpr std::uint32_t kAbiVersion = 1u;
    static constexpr std::size_t kNodeBytes = sizeof(OctreeRaymarchNode);
    static constexpr std::size_t kRootBytes = sizeof(OctreeRaymarchRoot);
    static constexpr std::size_t kNodeAlignment = 16u;
    static constexpr std::size_t kRootAlignment = 16u;

    static_assert(kNodeBytes == 96u, "raymarch node ABI must stay 96 bytes");
    static_assert(kRootBytes == 48u, "raymarch root ABI must stay 48 bytes");
    static_assert(kNodeBytes % kNodeAlignment == 0u);
    static_assert(kRootBytes % kRootAlignment == 0u);

    static bool checkedBytes(std::size_t count, std::size_t recordBytes,
                             std::size_t* outBytes) {
        if (!outBytes) return false;
        if (count > SIZE_MAX / recordBytes) return false;
        *outBytes = count * recordBytes;
        return true;
    }

    static bool validateTable(const OctreeRaymarchTable& table,
                              std::size_t maxNodes, std::size_t maxRoots,
                              std::string* diagnostic = nullptr) {
        if (table.nodes.empty() || table.layerRoots.empty()) {
            if (diagnostic) *diagnostic = "target table is empty";
            return false;
        }
        if (table.nodes.size() > maxNodes) {
            if (diagnostic) *diagnostic = "target node count exceeds cap";
            return false;
        }
        if (table.layerRoots.size() > maxRoots) {
            if (diagnostic) *diagnostic = "target root count exceeds cap";
            return false;
        }
        if (table.layerProceduralBrushes.size() != table.layerRoots.size() ||
            table.layerBrushIndices.size() != table.layerRoots.size()) {
            if (diagnostic) *diagnostic = "target layer host metadata mismatch";
            return false;
        }
        std::size_t nodeBytes = 0;
        std::size_t rootBytes = 0;
        if (!checkedBytes(table.nodes.size(), kNodeBytes, &nodeBytes) ||
            !checkedBytes(table.layerRoots.size(), kRootBytes, &rootBytes) ||
            nodeBytes > SIZE_MAX - rootBytes) {
            if (diagnostic) *diagnostic = "target table byte size overflow";
            return false;
        }
        for (const OctreeRaymarchRoot& root : table.layerRoots) {
            if (root.nodeIndex >= table.nodes.size()) {
                if (diagnostic) *diagnostic = "root node index out of range";
                return false;
            }
        }
        return true;
    }
};
