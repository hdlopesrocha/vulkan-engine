#pragma once

#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuTable.hpp"

// Packs a compressed CPU document into the flat GPU table. Native encodings
// cover Structural, CompactStructural, Dense, Fourier, LowRank, Wavelet,
// Progressive, OriginalTree, Lorenzo, BlockFloat and AdaptiveQuant; the
// runtime policy selects direct compressed payloads or predecoded dense
// lattices via SdfGpuRuntimeSelector.
class SdfCompressedGpuPacker {
public:
    static SdfCompressedGpuTable pack(const SdfCompressedOctree& document);
    static SdfCompressedGpuTable pack(const SdfCompressedOctree& document,
                                      const SdfCompressionConfig& config);
};
