#pragma once

#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfCompressionStats.hpp"
#include "src/geometry/octree/compression/SdfSourceTree.hpp"

// Entry point of the adaptive SDF compression subsystem. Chooses the selected
// algorithm (or adaptive Hybrid region decomposition), validates measured
// error and returns a compressed document preserving shared template refs.
class SdfCompressionEngine {
public:
    static SdfCompressedOctree compress(const SdfSourceTree& source,
                                        const SdfCompressionConfig& config);
    static SdfCompressedOctree compress(const Octree& tree,
                                        const SdfCompressionConfig& config);
    static SdfCompressionStats summarize(const SdfCompressedOctree& document);
    static SdfCompressedOctree compressRegion(const SdfSourceTree& source,
                                              int32_t nodeIndex,
                                              const SdfCompressionConfig& config);
};
