#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>
#include "src/render/gpu/core/VmaTypes.hpp"

struct TextureImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    uint32_t mipLevels = 1;
};
