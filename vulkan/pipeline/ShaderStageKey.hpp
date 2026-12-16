#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <vector>

// Content-based identity of one shader stage. The VkShaderModule itself is not
// part of the key (modules are reusable across pipelines); the SPIR-V content
// identity, entry point and specialization constants are.
struct ShaderStageKey {
    VkShaderStageFlagBits stage = static_cast<VkShaderStageFlagBits>(0);
    std::string entryPoint = "main";
    uint64_t moduleHash = 0;
    uint64_t moduleSize = 0;
    // Canonical serialization of VkSpecializationInfo (entries sorted by
    // constantID followed by their raw value bytes). Empty when unused.
    std::vector<uint8_t> specialization;

    std::vector<uint8_t> serialize() const;
    bool operator==(const ShaderStageKey& other) const = default;
};
