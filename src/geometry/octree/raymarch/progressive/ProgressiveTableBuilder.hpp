#pragma once

#include <cstddef>
#include <cstdint>

#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveDiagnostic.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveStatus.hpp"

// CPU-only deterministic bridge from a valid ProgressiveNodeSet to the
// existing immutable OctreeRaymarchTable CPU record/root structures. It emits
// the existing 96-byte node layout and compact child masks/non-surface
// types/pruned fallback masks without any parallel GPU format. Never silently
// drops nodes or changes classification when limits are exceeded: returns a
// typed failure and leaves output untouched.
class ProgressiveTableBuilder {
public:
    // Default root limit matches the existing CPU scene/renderer root budget
    // (32); callers may supply their own limit explicitly.
    static constexpr std::size_t kDefaultMaxRoots = 32u;

    static ProgressiveStatus build(
        const ProgressiveNodeSet& nodeSet, std::size_t maxNodes,
        OctreeRaymarchTable& out, ProgressiveDiagnostic* diagnostic = nullptr) {
        return build(nodeSet, maxNodes, kDefaultMaxRoots, out, diagnostic);
    }

    static ProgressiveStatus build(
        const ProgressiveNodeSet& nodeSet, std::size_t maxNodes,
        std::size_t maxRoots, OctreeRaymarchTable& out,
        ProgressiveDiagnostic* diagnostic = nullptr);
};
