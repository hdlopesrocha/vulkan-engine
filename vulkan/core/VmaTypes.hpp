#pragma once

#include <vulkan/vulkan.h>

// Opaque VMA handle types. Headers that only store or pass handles by value can
// include this instead of the ~20k-line vk_mem_alloc.h; translation units that
// call the VMA API include VmaConfig.hpp.
VK_DEFINE_HANDLE(VmaAllocator)
VK_DEFINE_HANDLE(VmaAllocation)
