#pragma once

#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableParityResult.hpp"

// Normalized semantic parity comparison for CPU raymarch tables. Addressing
// fields (node array order, compact childBase, root nodeIndex) are normalized
// by canonical root sorting and breadth-first child traversal; exact node
// payload fields, layer root metadata/AABBs, masks/types/fallback bits and
// host brush provenance metadata are retained. Version/incremental-signature
// fields are not semantic table content and are ignored.
class ProgressiveTableParity {
public:
    static bool normalize(const OctreeRaymarchTable& input,
                          OctreeRaymarchTable& out);
    static ProgressiveTableParityResult compare(
        const OctreeRaymarchTable& progressive,
        const OctreeRaymarchTable& baseline);
};
