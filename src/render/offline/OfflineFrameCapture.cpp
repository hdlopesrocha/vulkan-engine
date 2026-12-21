#include "src/render/offline/OfflineFrameCapture.hpp"

#include <chrono>
#include <iostream>

#include "src/render/gpu/core/VmaConfig.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/scene/RendererUtils.hpp"

namespace {

double steadyNowSeconds() {
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

OfflineFrameCapture::OfflineFrameCapture() = default;
OfflineFrameCapture::~OfflineFrameCapture() = default;

bool OfflineFrameCapture::create(VulkanApp* app, const Config& config, std::string* error) {
    if (!app || app->device == VK_NULL_HANDLE) {
        if (error) *error = "offline capture: invalid Vulkan application";
        return false;
    }
    if (config.width == 0 || config.height == 0) {
        if (error) *error = "offline capture: output resolution must be non-zero";
        return false;
    }
    destroy(app);
    width_ = config.width;
    height_ = config.height;
    ringSize_ = config.ringSize == 0 ? kMaxSlots : config.ringSize;
    ringSize_ = ringSize_ < 1 ? 1 : (ringSize_ > kMaxSlots ? kMaxSlots : ringSize_);
    colorFormat_ = app->getSwapchainImageFormat();
    for (uint32_t i = 0; i < kMaxSlots; ++i) {
        if (!createSlot(app, i, error)) {
            destroy(app);
            return false;
        }
    }
    created_ = true;
    return true;
}

bool OfflineFrameCapture::createSlot(VulkanApp* app, uint32_t index, std::string* error) {
    Slot& slot = slots_[index];
    VkDevice device = app->device;
    try {
        const VkDeviceSize stagingSize = static_cast<VkDeviceSize>(width_) *
                                         static_cast<VkDeviceSize>(height_) * 4u;
        slot.stagingBytes = static_cast<size_t>(stagingSize);
        // Host-visible coherent staging slot; zeroInit=false (copy overwrites).
        slot.staging = app->createBuffer(stagingSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                         false);
        if (slot.staging.buffer == VK_NULL_HANDLE || slot.staging.mappedData == nullptr) {
            if (error) *error = "offline capture: failed to create staging buffer";
            return false;
        }
        RendererUtils::createImage2DWithVma(
            device, app, width_, height_, colorFormat_,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, "OfflineFrameCapture: color",
            slot.colorImage, slot.colorAllocation, slot.colorMemory, slot.colorView);
        RendererUtils::createImage2DWithVma(
            device, app, width_, height_, VK_FORMAT_D32_SFLOAT,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT, "OfflineFrameCapture: depth",
            slot.depthImage, slot.depthAllocation, slot.depthMemory, slot.depthView);

        QueueFamilyIndices indices = app->findQueueFamilies(app->physicalDevice);
        if (!indices.graphicsFamily.has_value()) {
            if (error) *error = "offline capture: no graphics queue family";
            return false;
        }
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = indices.graphicsFamily.value();
        if (vkCreateCommandPool(device, &poolInfo, nullptr, &slot.pool) != VK_SUCCESS) {
            if (error) *error = "offline capture: failed to create command pool";
            return false;
        }
        app->resources.addCommandPool(slot.pool, "OfflineFrameCapture: pool");
        VkCommandBufferAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        alloc.commandPool = slot.pool;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(device, &alloc, &slot.cmd) != VK_SUCCESS) {
            if (error) *error = "offline capture: failed to allocate command buffer";
            return false;
        }
    } catch (const std::exception& e) {
        if (error) *error = std::string("offline capture: ") + e.what();
        return false;
    }
    return true;
}

void OfflineFrameCapture::destroySlotResources(VulkanApp* app, Slot& slot) {
    if (!app) return;
    VkDevice device = app->device;
    if (slot.fence != VK_NULL_HANDLE) {
        if (app->resources.removeFence(slot.fence))
            VulkanApp::destroyFence(device, slot.fence);
        slot.fence = VK_NULL_HANDLE;
    }
    if (slot.pool != VK_NULL_HANDLE) {
        if (app->resources.removeCommandPool(slot.pool))
            vkDestroyCommandPool(device, slot.pool, nullptr);
        slot.pool = VK_NULL_HANDLE;
        slot.cmd = VK_NULL_HANDLE;
    }
    if (slot.colorView != VK_NULL_HANDLE) {
        if (app->resources.removeImageView(slot.colorView))
            vkDestroyImageView(device, slot.colorView, nullptr);
        slot.colorView = VK_NULL_HANDLE;
    }
    if (slot.colorImage != VK_NULL_HANDLE) {
        app->destroyImageWithVma(slot.colorImage, slot.colorAllocation, slot.colorMemory);
        slot.colorImage = VK_NULL_HANDLE;
        slot.colorAllocation = VK_NULL_HANDLE;
        slot.colorMemory = VK_NULL_HANDLE;
    }
    if (slot.depthView != VK_NULL_HANDLE) {
        if (app->resources.removeImageView(slot.depthView))
            vkDestroyImageView(device, slot.depthView, nullptr);
        slot.depthView = VK_NULL_HANDLE;
    }
    if (slot.depthImage != VK_NULL_HANDLE) {
        app->destroyImageWithVma(slot.depthImage, slot.depthAllocation, slot.depthMemory);
        slot.depthImage = VK_NULL_HANDLE;
        slot.depthAllocation = VK_NULL_HANDLE;
        slot.depthMemory = VK_NULL_HANDLE;
    }
    if (slot.staging.buffer != VK_NULL_HANDLE) {
        app->destroyBuffer(slot.staging);
        slot.staging = Buffer{};
    }
    slot.stagingBytes = 0;
    slot.fencePending = false;
    slot.stagingBusy = false;
    slot.recordOpen = false;
}

void OfflineFrameCapture::destroySlot(VulkanApp* app, uint32_t index) {
    destroySlotResources(app, slots_[index]);
}

void OfflineFrameCapture::destroy(VulkanApp* app) {
    if (!app) {
        created_ = false;
        return;
    }
    for (uint32_t i = 0; i < kMaxSlots; ++i) destroySlot(app, i);
    pendingOrder_.clear();
    created_ = false;
    width_ = height_ = 0;
}

bool OfflineFrameCapture::acquireSlot(VulkanApp* app, uint32_t slot, const std::function<bool()>& shouldCancel,
                                      std::string* error) {
    (void)error;
    if (!created_ || slot >= kMaxSlots) return false;
    Slot& s = slots_[slot];
    for (;;) {
        if (shouldCancel && shouldCancel()) return false;
        {
            std::unique_lock<std::mutex> lk(stateMutex_);
            if (!s.stagingBusy && !s.fencePending && !s.recordOpen) {
                s.stagingBusy = false;
                break;
            }
        }
        if (s.fencePending) {
            // Poll the fence (bounded wait) so a completed slot can become
            // reusable even if pollCompleted was not called for it yet.
            VkResult st = VulkanApp::getFenceStatus(app->device, s.fence);
            if (st == VK_SUCCESS) {
                // Completion is normally consumed by pollCompleted() in order;
                // waiting here only happens if the caller exceeded ring size.
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            if (st != VK_NOT_READY) {
                if (error) *error = "offline capture: fence wait failed";
                return false;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    // Reset and begin the slot command buffer.
    VkResult rr = vkResetCommandPool(app->device, s.pool, 0);
    if (rr != VK_SUCCESS) {
        if (error) *error = "offline capture: vkResetCommandPool failed";
        return false;
    }
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(s.cmd, &bi) != VK_SUCCESS) {
        if (error) *error = "offline capture: vkBeginCommandBuffer failed";
        return false;
    }
    s.recordOpen = true;
    return true;
}

VkCommandBuffer OfflineFrameCapture::beginRecord(VulkanApp* app, uint32_t slot, std::string* error) {
    if (!created_ || slot >= kMaxSlots) return VK_NULL_HANDLE;
    Slot& s = slots_[slot];
    if (!s.recordOpen || s.cmd == VK_NULL_HANDLE) {
        if (error) *error = "offline capture: slot not acquired";
        return VK_NULL_HANDLE;
    }
    // Explicit Synchronization2 barriers, documented:
    // 1) Color: previous contents are discarded; synchronize color attachment
    //    writes against all prior GPU work (layout UNDEFINED -> ATTACHMENT).
    // 2) Depth: clearOp discards; transition UNDEFINED -> depth attachment.
    VkImageMemoryBarrier2 barriers[2]{};
    barriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barriers[0].srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
    barriers[0].srcAccessMask = 0;
    barriers[0].dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barriers[0].dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT |
                                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
    barriers[0].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barriers[0].newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[0].image = s.colorImage;
    barriers[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    barriers[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barriers[1].srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
    barriers[1].srcAccessMask = 0;
    barriers[1].dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                               VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    barriers[1].dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    barriers[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barriers[1].newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    barriers[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[1].image = s.depthImage;
    barriers[1].subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};

    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 2;
    dep.pImageMemoryBarriers = barriers;
    vkCmdPipelineBarrier2(s.cmd, &dep);
    return s.cmd;
}

VkImageView OfflineFrameCapture::colorView(uint32_t slot) const {
    return slot < kMaxSlots ? slots_[slot].colorView : VK_NULL_HANDLE;
}

VkImageView OfflineFrameCapture::depthView(uint32_t slot) const {
    return slot < kMaxSlots ? slots_[slot].depthView : VK_NULL_HANDLE;
}

bool OfflineFrameCapture::submitSlot(VulkanApp* app, uint32_t slot, const CompletedFrame& meta,
                                     double recordSeconds, std::string* error) {
    if (!created_ || slot >= kMaxSlots) return false;
    Slot& s = slots_[slot];
    if (!s.recordOpen || s.cmd == VK_NULL_HANDLE) {
        if (error) *error = "offline capture: submit without open record";
        return false;
    }
    // Color attachment writes -> transfer read for the readback copy.
    VkImageMemoryBarrier2 copyBarrier{};
    copyBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    copyBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    copyBarrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    copyBarrier.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    copyBarrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    copyBarrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    copyBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    copyBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    copyBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    copyBarrier.image = s.colorImage;
    copyBarrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &copyBarrier;
    vkCmdPipelineBarrier2(s.cmd, &dep);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;   // tightly packed
    region.bufferImageHeight = 0;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {width_, height_, 1};
    vkCmdCopyImageToBuffer(s.cmd, s.colorImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           s.staging.buffer, 1, &region);

    if (vkEndCommandBuffer(s.cmd) != VK_SUCCESS) {
        s.recordOpen = false;
        if (error) *error = "offline capture: vkEndCommandBuffer failed";
        return false;
    }
    s.recordOpen = false;

    VkFenceCreateInfo fi{};
    fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    if (vkCreateFence(app->device, &fi, nullptr, &fence) != VK_SUCCESS) {
        if (error) *error = "offline capture: vkCreateFence failed";
        return false;
    }
    app->resources.addFence(fence, "OfflineFrameCapture: frame fence");
    VkResult r = app->submitOfflineCommandBuffer(s.cmd, fence);
    if (r != VK_SUCCESS) {
        app->resources.removeFence(fence);
        VulkanApp::destroyFence(app->device, fence);
        if (error) *error = "offline capture: offline queue submission failed";
        return false;
    }
    s.fence = fence;
    s.fencePending = true;
    s.meta = meta;
    s.meta.renderSeconds = recordSeconds;
    s.submitTimeSeconds = steadyNowSeconds();
    {
        std::lock_guard<std::mutex> lk(stateMutex_);
        s.stagingBusy = true;
        pendingOrder_.push_back(slot);
    }
    return true;
}

bool OfflineFrameCapture::pollCompleted(VulkanApp* app, CompletedFrame& out) {
    if (pendingOrder_.empty()) return false;
    const uint32_t slot = pendingOrder_.front();
    Slot& s = slots_[slot];
    if (!s.fencePending || s.fence == VK_NULL_HANDLE) return false;
    VkResult st = VulkanApp::getFenceStatus(app->device, s.fence);
    if (st == VK_NOT_READY) return false;
    if (st != VK_SUCCESS) return false;

    // The staging allocation is host-visible but not guaranteed coherent on
    // every VMA-selected memory type; make the GPU copy visible to the CPU
    // before the encoder worker reads the mapped range.
    if (VmaAllocator allocator = app->getVmaAllocator();
        allocator != VK_NULL_HANDLE && s.staging.allocation != VK_NULL_HANDLE) {
        vmaInvalidateAllocation(allocator, s.staging.allocation, 0, s.stagingBytes);
    }
    // Run deferred fence callbacks (one-shot wait semaphores) while the fence
    // is still tracked, then retire the fence.
    app->processPendingCommandBuffers();
    app->applyPendingLayoutUpdatesForCommandBuffer(s.cmd);
    if (app->resources.removeFence(s.fence))
        VulkanApp::destroyFence(app->device, s.fence);
    s.fence = VK_NULL_HANDLE;
    s.fencePending = false;
    out = s.meta;
    out.slot = slot;
    out.readbackSeconds = std::max(0.0, steadyNowSeconds() - s.submitTimeSeconds);
    pendingOrder_.pop_front();
    return true;
}

const uint8_t* OfflineFrameCapture::stagingData(uint32_t slot) const {
    if (slot >= kMaxSlots) return nullptr;
    return static_cast<const uint8_t*>(slots_[slot].staging.mappedData);
}

size_t OfflineFrameCapture::stagingSize(uint32_t slot) const {
    return slot < kMaxSlots ? slots_[slot].stagingBytes : 0;
}

void OfflineFrameCapture::releaseStaging(uint32_t slot) {
    if (slot >= kMaxSlots) return;
    {
        std::lock_guard<std::mutex> lk(stateMutex_);
        slots_[slot].stagingBusy = false;
    }
    stateCv_.notify_all();
}

uint32_t OfflineFrameCapture::pendingSubmissions() const {
    return static_cast<uint32_t>(pendingOrder_.size());
}

bool OfflineFrameCapture::isSlotInUse(uint32_t slot) const {
    if (slot >= kMaxSlots) return true;
    const Slot& s = slots_[slot];
    std::lock_guard<std::mutex> lk(stateMutex_);
    return s.fencePending || s.stagingBusy || s.recordOpen;
}

void OfflineFrameCapture::waitForAllSubmissions(VulkanApp* app) {
    // Wait for every outstanding fence without consuming the ordered pending
    // queue: the controller/encoder worker must observe each completed frame.
    for (uint32_t slot : pendingOrder_) {
        Slot& s = slots_[slot];
        if (s.fencePending && s.fence != VK_NULL_HANDLE) {
            VulkanApp::waitFence(app->device, s.fence);
        }
    }
}
