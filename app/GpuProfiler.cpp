#include "GpuProfiler.hpp"

#include <iostream>
#include <stdexcept>

#include "../vulkan/core/VulkanApp.hpp"

namespace app {

GpuProfiler::~GpuProfiler() = default;

bool GpuProfiler::hasPool(uint32_t frame) const {
    return frame < pools_.size() && pools_[frame] != VK_NULL_HANDLE;
}

void GpuProfiler::create(VulkanApp* app) {
    if (app == nullptr) return;
    app_ = app;

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(app->getPhysicalDevice(), &properties);
    timestampPeriod_ = properties.limits.timestampPeriod;
    if (timestampPeriod_ <= 0.0f) return;

    VkQueryPoolCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    info.queryType = VK_QUERY_TYPE_TIMESTAMP;
    info.queryCount = kQueryCount;
    for (uint32_t frame = 0; frame < kFramesInFlight; ++frame) {
        if (vkCreateQueryPool(app->getDevice(), &info, nullptr, &pools_[frame]) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create timestamp query pool");
        }
    }

    // Pre-reset every slot once (the setup path may block): a discarded async
    // task (exception before its in-CB reset records) would otherwise leave
    // pristine queries behind, tripping "query not reset" on the first readback.
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        for (uint32_t frame = 0; frame < kFramesInFlight; ++frame) {
            vkCmdResetQueryPool(cmd, pools_[frame], 0, kQueryCount);
        }
    });

    // Stall hook: when VulkanApp detects a GPU ring hang, read every pool with
    // availability bits and name the pass whose end timestamp is missing.
    app->onFrameStall = [this](uint32_t) { dumpStall(app_); };
}

void GpuProfiler::destroy(VulkanApp* app) {
    if (app == nullptr) return;
    for (VkQueryPool& pool : pools_) {
        if (pool != VK_NULL_HANDLE) {
            vkDestroyQueryPool(app->getDevice(), pool, nullptr);
            pool = VK_NULL_HANDLE;
        }
    }
    ready_.fill(false);
    app_ = nullptr;
}

void GpuProfiler::resetSlot(VkCommandBuffer cmd, uint32_t frame, uint32_t first,
                            uint32_t count) {
    if (!enabled_ || !hasPool(frame) || cmd == VK_NULL_HANDLE) return;
    vkCmdResetQueryPool(cmd, pools_[frame], first, count);
    ready_[frame] = true;
}

void GpuProfiler::markTop(VkCommandBuffer cmd, uint32_t frame, uint32_t slot) {
    if (!enabled_ || !hasPool(frame) || cmd == VK_NULL_HANDLE) return;
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, pools_[frame], slot);
}

void GpuProfiler::markBottom(VkCommandBuffer cmd, uint32_t frame, uint32_t slot) {
    if (!enabled_ || !hasPool(frame) || cmd == VK_NULL_HANDLE) return;
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pools_[frame], slot);
}

void GpuProfiler::readback(VulkanApp* app, uint32_t frame) {
    if (app == nullptr || !enabled_ || !hasPool(frame) || !ready_[frame]) return;

    auto msDiff = [&](uint64_t endTs, uint64_t startTs) -> float {
        return static_cast<float>(endTs - startTs) * timestampPeriod_ * 1e-6f;
    };
    struct QueryResult {
        uint64_t value;
        uint64_t availability;
    };

    // vkGetQueryPoolResults may return VK_NOT_READY when a query in the range
    // is still pending (VK_QUERY_RESULT_WAIT_BIT is deliberately not set so the
    // profiler never stalls a frame). With WITH_AVAILABILITY the per-query bits
    // are still written, so accept both codes and let the availability checks
    // below decide which timestamps are usable.
    auto queryReady = [](VkResult r) {
        return r == VK_SUCCESS || r == VK_NOT_READY;
    };

    // Group A: depth prepass + sky (slots 6-9).
    QueryResult a[4] = {};
    const VkResult rA =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 6, 4, sizeof(a), a,
                              sizeof(a[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rA)) {
        if (a[0].availability) times_.depthPrepass = msDiff(a[1].value, a[0].value);
        if (a[2].availability) times_.sky = msDiff(a[3].value, a[2].value);
    }

    // Group B: solid draw, vegetation, water, postprocess, imgui (slots 10-19).
    QueryResult b[10] = {};
    const VkResult rB =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 10, 10, sizeof(b), b,
                              sizeof(b[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rB)) {
        if (b[0].availability) times_.solidDraw = msDiff(b[1].value, b[0].value);
        if (b[2].availability) times_.vegetation = msDiff(b[3].value, b[2].value);
        if (b[4].availability) times_.water = msDiff(b[5].value, b[4].value);
        if (b[6].availability) times_.postProcess = msDiff(b[7].value, b[6].value);
        if (b[8].availability) times_.imgui = msDiff(b[9].value, b[8].value);
    }

    // Group D: SDF engine (slots 22-23).
    QueryResult d[2] = {};
    const VkResult rD =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 22, 2, sizeof(d), d,
                              sizeof(d[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rD)) {
        if (d[0].availability) times_.sdf = msDiff(d[1].value, d[0].value);
    }

    // Octree split intervals: traversal (0/1) and shading (2/3). The sum is
    // kept for the compact UI/log column; gpuTotal adds traversal plus the
    // solid pass (which already contains shading, impostors and droplets).
    QueryResult o[4] = {};
    const VkResult rO =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 0, 4, sizeof(o), o,
                              sizeof(o[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rO)) {
        times_.octreeTraversal = o[0].availability
            ? msDiff(o[1].value, o[0].value) : 0.0f;
        times_.octreeShading = o[2].availability
            ? msDiff(o[3].value, o[2].value) : 0.0f;
        times_.octreeMarch = times_.octreeTraversal + times_.octreeShading;
    }

    // Throttled console dump so slow frames are attributable from run.log.
    static uint32_t printTick = 0;
    if ((++printTick & 0x1F) == 0) {
        const float total = times_.gpuTotal();
        if (total > 40.0f) {
            std::cout << "[gpu] total=" << total << " depth=" << times_.depthPrepass
                      << " sky=" << times_.sky << " solid=" << times_.solidDraw
                      << " veg=" << times_.vegetation << " water=" << times_.water
                      << " sdf=" << times_.sdf
                      << " octree=" << times_.octreeMarch
                      << " octreeT=" << times_.octreeTraversal
                      << " octreeS=" << times_.octreeShading
                      << " post=" << times_.postProcess << " imgui=" << times_.imgui
                      << " fps=" << times_.fps << std::endl;
        }
    }
}

void GpuProfiler::dumpStall(VulkanApp* app) {
    if (app == nullptr) return;

    // Real slot map. Each query contributes a value+availability pair; the
    // availability bit marks the missing end timestamp of the stuck pass.
    struct Interval {
        const char* name;
        uint32_t start;
        uint32_t end;
    };
    static constexpr Interval intervals[] = {
        {"octree-traversal", 0, 1},
        {"octree-shading", 2, 3},
        {"depth", 6, 7},
        {"sky", 8, 9},
        {"solid", 10, 11},
        {"vegetation", 12, 13},
        {"water", 14, 15},
        {"post", 16, 17},
        {"imgui", 18, 19},
        {"sdf", 22, 23},
    };

    for (uint32_t frame = 0; frame < kFramesInFlight; ++frame) {
        if (!hasPool(frame)) continue;
        // Timestamp pools cannot use PARTIAL_BIT (VUID ...-09439); the
        // availability bit marks the missing end timestamp of the stuck pass.
        std::array<uint64_t, kQueryCount * 2> ts{};
        const VkResult r = vkGetQueryPoolResults(app->getDevice(), pools_[frame], 0,
                                                 kQueryCount, sizeof(ts), ts.data(),
                                                 sizeof(uint64_t) * 2,
                                                 VK_QUERY_RESULT_64_BIT |
                                                     VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
        // A stalled pool necessarily contains unfinished queries, so
        // VK_NOT_READY is the expected result, not an error: the availability
        // bits still identify the missing end timestamp (the stuck pass).
        if (r != VK_SUCCESS && r != VK_NOT_READY) continue;
        std::cerr << "[stall] pool " << frame << " timestamps:\n";
        for (const Interval& interval : intervals) {
            const uint64_t startVal = ts[2 * interval.start];
            const uint64_t startAvail = ts[2 * interval.start + 1];
            const uint64_t endVal = ts[2 * interval.end];
            const uint64_t endAvail = ts[2 * interval.end + 1];
            const bool haveStart = startAvail != 0 && startVal != 0;
            const bool haveEnd = endAvail != 0 && endVal != 0;
            std::cerr << "[stall]   " << interval.name
                      << (haveEnd ? " DONE " : (haveStart ? " STUCK " : "  idle "))
                      << " start=" << startVal << " end=" << endVal << "\n";
        }
    }
}

} // namespace app
