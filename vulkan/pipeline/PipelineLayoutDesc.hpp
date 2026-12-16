#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

// Canonical description of a VkPipelineLayout. Set layouts are identified by
// their canonical content keys when supplied (else by handle identity), and
// push-constant ranges are sorted because their declaration order does not
// affect pipeline compatibility.
struct PipelineLayoutDesc {
    std::vector<VkDescriptorSetLayout> setLayouts;
    // Optional parallel canonical keys for setLayouts (produced by
    // DescriptorSetLayoutRegistry::getKey). Empty/unknown entries fall back to
    // the handle identity.
    std::vector<std::vector<uint8_t>> setLayoutContentKeys;
    std::vector<VkPushConstantRange> pushConstantRanges;
    VkPipelineLayoutCreateFlags flags = 0;

    std::vector<uint8_t> serialize() const;
    bool operator==(const PipelineLayoutDesc& other) const {
        return serialize() == other.serialize();
    }
};
