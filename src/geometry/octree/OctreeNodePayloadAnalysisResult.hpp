#pragma once

#include <cstdint>

// Measured payload-sharing breakdown for an octree: compares full node
// payload deduplication with separate SDF-lattice and material-only sharing,
// and reports actual pooled node/payload bytes versus the inline baseline.
struct OctreeNodePayloadAnalysisResult {
    uint64_t nodes = 0;
    uint64_t uniqueFullPayloads = 0;
    uint64_t uniqueSdfLattices = 0;
    uint64_t uniqueMaterialStates = 0;
    uint64_t inlineNodeBytes = 0;
    uint64_t dedupNodeBytes = 0;
    uint64_t poolEntryBytes = 0;
    uint64_t uniqueInlinePayloadBytes = 0;
    uint64_t separateSdfBytes = 0;
    uint64_t separateMaterialBytes = 0;
    uint64_t fullDedupSavedBytes = 0;
    uint64_t separateDedupSavedBytes = 0;
    double fullDedupRatio() const {
        return dedupNodeBytes > 0u
            ? static_cast<double>(inlineNodeBytes) /
              static_cast<double>(dedupNodeBytes) : 1.0;
    }
};
