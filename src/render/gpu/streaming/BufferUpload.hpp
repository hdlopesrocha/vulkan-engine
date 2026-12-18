#pragma once

#include <cstddef>
#include <vector>

#include <vulkan/vulkan.h>

#include "src/render/gpu/resources/Buffer.hpp"

namespace streaming {

// One GPU destination buffer plus the exact CPU bytes that must be copied into it.
// dst is a device-local buffer whose handle was created on the MAIN thread,
// so worker threads only ever touch `cpuData` (plain RAM).
struct BufferUpload {
    Buffer        dst{};              // destination device-local buffer (EXCLUSIVE, graphics family)
    VkDeviceSize  dstOffset = 0;      // byte offset inside dst
    std::vector<std::byte> cpuData;   // CPU mesh data; moved through the queue, never copied on the hot path
};

} // namespace streaming
