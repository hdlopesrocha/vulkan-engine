#pragma once

#include <vulkan/vulkan.h>
#include <array>
#include <vector>

#include "src/render/gpu/resources/Buffer.hpp"

// Three host-visible descriptor buffers (one per frame-in-flight) holding the
// full set-0 image/buffer descriptors, written via vkGetDescriptorEXT
// (DescriptorBuffer wrapper) instead of vkUpdateDescriptorSets.
struct Set0DescriptorBuffers {
    std::vector<Buffer> buffers;                 // one per frame
    std::vector<VkDeviceAddress> addresses;      // device address per frame
    VkDeviceSize setSize = 0;                    // aligned set-0 byte size
    // Highest set-0 binding is 48 (surface-effect layer pool); keep the array
    // one past it so operator[] is always valid.
    static constexpr uint32_t kMaxBinding = 48;
    std::array<VkDeviceSize, kMaxBinding + 1> bindingOffsets{}; // driver binding offsets
    bool ready = false;
};
