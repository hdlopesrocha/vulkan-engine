#pragma once

#include <atomic>
#include <cstdint>

namespace RendererUtils {

// Per-frame vkCmdPipelineBarrier2 accounting. `endFrameReport` is defined in
// RendererUtils.cpp.
struct BarrierStats {
    inline static std::atomic<uint64_t> frameCalls{0};
    inline static std::atomic<uint64_t> frameImageBarriers{0};
    inline static std::atomic<uint64_t> frameIndex{0};

    static void noteBarrier(uint64_t imageBarrierCount) {
        frameCalls.fetch_add(1, std::memory_order_relaxed);
        frameImageBarriers.fetch_add(imageBarrierCount, std::memory_order_relaxed);
    }
    static void beginFrame() {
        frameCalls.store(0, std::memory_order_relaxed);
        frameImageBarriers.store(0, std::memory_order_relaxed);
    }
    static void endFrameReport(uint64_t warnThreshold = 20);
};

} // namespace RendererUtils
