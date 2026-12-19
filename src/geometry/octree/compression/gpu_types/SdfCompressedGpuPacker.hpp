#pragma once

#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuTable.hpp"

// Packs a compressed CPU document into the flat GPU table. Structural, dense
// symbol/original and Fourier and low-rank payloads are stored in their native
// compact encodings; wavelet/progressive templates are reconstructed to a
// dense lattice for the experimental GPU evaluation path.
class SdfCompressedGpuPacker {
public:
    static SdfCompressedGpuTable pack(const SdfCompressedOctree& document);
};
