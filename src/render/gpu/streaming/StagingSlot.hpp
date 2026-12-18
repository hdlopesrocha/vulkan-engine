#pragma once

#include <cstddef>
#include <functional>

#include <vulkan/vulkan.h>

#include "src/render/gpu/core/VmaTypes.hpp"

namespace streaming {

// One reusable staging resource. A staging slot owns everything needed to move
// one chunk's worth of mesh data to the GPU:
//   - a host-visible, persistently-mapped staging buffer (TRANSFER_SRC)
//   - a dedicated command buffer (reset, not reallocated, between uses)
//   - a fence used for non-blocking completion polling
//   - a binary semaphore signaled by the transfer submission so the render
//     frame can wait on it (cross-queue hazard tracking)
//
// A slot is reused ONLY after the GPU has finished the transfer that used it
// (fence signaled / timeline value reached). While busy it is not handed out.
struct StagingSlot {
    VkBuffer      buffer    = VK_NULL_HANDLE;
    VmaAllocation alloc     = VK_NULL_HANDLE;
    void*         mapped    = nullptr;
    VkDeviceSize  size      = 0;

    VkCommandBuffer cmd     = VK_NULL_HANDLE;
    VkFence         fence   = VK_NULL_HANDLE;
    VkSemaphore     signalSem = VK_NULL_HANDLE;   // binary, for frame waits

    bool     busy           = false;
    bool     waitRegistered = false; // binary signalSem already added as a frame wait
                                     // (a binary semaphore may be waited on only
                                     //  once; re-adding it on later frames is illegal)

    std::function<void()> onComplete; // main-thread callback fired when GPU done
};

} // namespace streaming
