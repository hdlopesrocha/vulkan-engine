#pragma once

#include <vulkan/vulkan.h>

// Single VMA configuration for every translation unit that calls the VMA API.
// VmaImpl.cpp defines VMA_IMPLEMENTATION after including this header.
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "../../../../third_party/VulkanMemoryAllocator/include/vk_mem_alloc.h"
#pragma GCC diagnostic pop
