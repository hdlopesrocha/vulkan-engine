#pragma once

#include <cstdint>

#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfSourceTree.hpp"

// Algorithm 1: exact bottom-up structural deduplication. Geometry-relevant
// corners, child topology and geometry flags are hashed, verified by complete
// equality and emitted as a deterministic template DAG. Material/appearance
// state is excluded from the geometry identity.
class SdfRecursiveCompressor {
public:
    static SdfCompressedOctree encode(const SdfSourceTree& source,
                                      const SdfCompressionConfig& config);
    static bool decode(const SdfCompressedOctree& compressed,
                       SdfSourceTree& out);
    static uint64_t structuralHash(const SdfSourceNode& node,
                                   const int32_t childTemplate[8]);
    static bool geometryEqual(const SdfSourceNode& a, const SdfSourceNode& b,
                              const int32_t childA[8], const int32_t childB[8]);
};
