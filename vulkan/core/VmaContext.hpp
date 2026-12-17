#pragma once

#include "VmaTypes.hpp"

class VmaContext {
public:
    VmaAllocator allocator = VK_NULL_HANDLE;

    void init(VkInstance instance, VkPhysicalDevice physDev, VkDevice dev);
    void destroy();
};
