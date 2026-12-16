#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

// Canonical description of one VkDescriptorSetLayout. Bindings store every
// property that affects compatibility: type, count, stage flags, binding flags
// and immutable samplers.
struct DescriptorSetLayoutDesc {
    struct Binding {
        uint32_t binding = 0;
        VkDescriptorType descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        uint32_t descriptorCount = 1;
        VkShaderStageFlags stageFlags = 0;
        std::vector<VkSampler> immutableSamplers;
        VkDescriptorBindingFlags bindingFlags = 0;

        bool operator==(const Binding& other) const = default;
    };

    VkDescriptorSetLayoutCreateFlags flags = 0;
    std::vector<Binding> bindings;

    // Explicit, deterministic byte serialization. Bindings are sorted by
    // binding number so declaration order cannot create duplicate layouts.
    std::vector<uint8_t> serialize() const;
    bool operator==(const DescriptorSetLayoutDesc& other) const {
        return serialize() == other.serialize();
    }
};
