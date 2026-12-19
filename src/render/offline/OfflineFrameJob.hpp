#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

#include <vulkan/vulkan.h>

// One completed GPU readback handed from the render thread to the encoder
// worker. `pixels` points into the capture ring's host-visible staging buffer
// (BGRA8/B8G8R8A8_SRGB or RGBA8, top-down) and is valid until `release()` is
// invoked; the worker must copy/accumulate before calling release().
struct OfflineFrameJob {
    uint32_t outputFrameIndex = 0; // project timeline frame index
    uint32_t outputOrdinal = 0;    // 0-based ordinal in the export range
    double timestampSeconds = 0.0;
    uint32_t sampleIndex = 0;
    uint32_t sampleCount = 1;
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    const uint8_t* pixels = nullptr;
    size_t sizeBytes = 0;
    double renderSeconds = 0.0;
    double readbackSeconds = 0.0;
    std::function<void()> release;
};
