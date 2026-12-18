#pragma once

#include <vulkan/vulkan.h>
#include "src/render/gpu/core/VmaTypes.hpp"
#include <vector>
#include <functional>
#include <cstddef>

#include "src/render/gpu/streaming/StagingSlot.hpp"

namespace streaming {

class StagingBufferPool {
public:
    void init(VmaAllocator vma, VkDevice device,
              uint32_t queueFamily, uint32_t slotCount, VkDeviceSize slotSize);

    // Returns a free slot, or nullptr if every slot is currently busy. This is
    // the ONLY back-pressure in the system: when all slots are busy the manager
    // simply stops submitting and continues next frame.
    StagingSlot* acquireFree();

    // Recycle a slot whose transfer has completed: reset fence + command buffer,
    // clear state. Does NOT run onComplete (the manager does that)..
    void reset(StagingSlot& s);

    std::vector<StagingSlot>& slots() { return slots_; }

    void destroy();

private:
    void createSlot(StagingSlot& s, VkDevice device, uint32_t queueFamily, VkDeviceSize slotSize);

    VmaAllocator            vma_ = VK_NULL_HANDLE;
    VkDevice                device_ = VK_NULL_HANDLE;
    VkCommandPool           cmdPool_ = VK_NULL_HANDLE;
    std::vector<StagingSlot> slots_;
};

} // namespace streaming
