#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuHeader.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuInstance.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuLod.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuSceneRoot.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuTemplate.hpp"

// Host-side flattened GPU compressed table. serializeWords() produces the
// single flat word buffer bound at set 2 binding 2 (shaders/ssbo/SdfCompressionTable.glsl).
// Layout: header, templates, instances, LODs, optional scene roots, payload.
struct SdfCompressedGpuTable {
    SdfCompressedGpuHeader header;
    std::vector<SdfCompressedGpuTemplate> templates;
    std::vector<SdfCompressedGpuInstance> instances;
    std::vector<SdfCompressedGpuLod> lods;
    // Empty for a single-document probe table; populated by
    // SdfCompressedSceneGpuPacker for runtime scene root dispatch.
    std::vector<SdfCompressedGpuSceneRoot> roots;
    std::vector<uint32_t> payload;

    // Expected payload start in flat uint32 words for the current vector sizes.
    uint32_t expectedPayloadOffsetWords() const;
    // True when magic/counts/layout and payload ranges are self-consistent.
    bool valid() const;
    uint64_t memoryBytes() const;
    std::vector<uint32_t> serializeWords() const;
};
static_assert(sizeof(SdfCompressedGpuHeader) + sizeof(SdfCompressedGpuTemplate) * 4 == 448,
              "compressed GPU table smoke layout check");
