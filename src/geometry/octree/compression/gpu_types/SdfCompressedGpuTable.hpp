#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuHeader.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuInstance.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuLod.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuTemplate.hpp"

// Host-side flattened GPU compressed table. serializeWords() produces the
// single flat word buffer bound at set 2 binding 2 (shaders/ssbo/SdfCompressionTable.glsl).
struct SdfCompressedGpuTable {
    SdfCompressedGpuHeader header;
    std::vector<SdfCompressedGpuTemplate> templates;
    std::vector<SdfCompressedGpuInstance> instances;
    std::vector<SdfCompressedGpuLod> lods;
    std::vector<uint32_t> payload;

    bool valid() const {
        return header.magic == 0x53434750u &&
               templates.size() == header.templateCount &&
               instances.size() == header.instanceCount &&
               lods.size() == header.lodCount &&
               payload.size() == header.payloadWordCount;
    }
    uint64_t memoryBytes() const;
    std::vector<uint32_t> serializeWords() const;
};
static_assert(sizeof(SdfCompressedGpuHeader) + sizeof(SdfCompressedGpuTemplate) * 4 == 448,
              "compressed GPU table smoke layout check");
