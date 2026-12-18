#pragma once

#include "src/render/gpu/pipeline/ShaderStageKey.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

// Canonical description of a compute pipeline.
struct ComputePipelineDesc {
    VkPipelineCreateFlags flags = 0;
    ShaderStageKey stage;
    std::vector<uint8_t> layoutKey;
    int32_t basePipelineIndex = -1;

    std::vector<uint8_t> serialize() const;
    bool operator==(const ComputePipelineDesc& other) const = default;
};
