#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuTable.hpp"

// Merges per-root compressed documents into one scene GPU table with root
// descriptors indexed by the renderer's layer-root order. Header reserved
// fields carry runtime LOD controls: reserved.x = rootCount (uint bits),
// reserved.y = explicitLodLevel (int bits), reserved.z = maxScreenSpaceError
// (float), reserved.w = lodHysteresisBand (float). Header flags bits:
// bit0 active, bit1 explicitLod, bit2 automaticLod, bit3 hysteresis.
class SdfCompressedSceneGpuPacker {
public:
    static SdfCompressedGpuTable pack(
        const std::vector<const SdfCompressedOctree*>& documents,
        const std::vector<uint32_t>& rootIndices,
        uint32_t rootCount,
        const SdfCompressionConfig& config);
};
