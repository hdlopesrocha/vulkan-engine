#include "src/app/controllers/GpuProfiler.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include "src/render/gpu/core/VulkanApp.hpp"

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

    // Core vkCmdWriteTimestamp2 needs Vulkan 1.3; the engine enables the
    // synchronization2 feature unconditionally at device creation, but query
    // the supported feature rather than assuming it so an older device falls
    // back to the legacy timestamp call.
    VkPhysicalDeviceSynchronization2Features sync2Support{};
    sync2Support.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES;
    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &sync2Support;
    vkGetPhysicalDeviceFeatures2(app->getPhysicalDevice(), &features2);
    sync2_ = properties.apiVersion >= VK_API_VERSION_1_3 &&
             sync2Support.synchronization2 == VK_TRUE;
    std::cout << "[GpuProfiler] timestamp stage: "
              << (sync2_ ? "ALL_COMMANDS (synchronization2)"
                         : "TOP/BOTTOM_OF_PIPE (legacy fallback)")
              << std::endl;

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
    if (sync2_) {
        // ALL_COMMANDS latches only after every previously submitted command
        // has completed, so the start mark cannot fire while the previous
        // frame's queue tail is still draining. A TOP_OF_PIPE start could,
        // which is why octreeT used to move when an unrelated later draw was
        // disabled.
        vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                             pools_[frame], slot);
        return;
    }
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, pools_[frame], slot);
}

void GpuProfiler::markBottom(VkCommandBuffer cmd, uint32_t frame, uint32_t slot,
                             VkPipelineStageFlags2 stage) {
    if (!enabled_ || !hasPool(frame) || cmd == VK_NULL_HANDLE) return;
    if (sync2_) {
        // The end mark defaults to full completion. A raster pass may pass a
        // narrower stage so the timestamp covers its fragment output even
        // when the driver's ALL_COMMANDS timestamp does not drain FS work.
        vkCmdWriteTimestamp2(cmd, stage, pools_[frame], slot);
        return;
    }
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

    // Group A: sky (slots 8-9). Slots 6-7 are the retired depth-prepass
    // interval and are never written, so they are not read.
    QueryResult a[2] = {};
    const VkResult rA =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 8, 2, sizeof(a), a,
                              sizeof(a[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rA)) {
        if (a[0].availability && a[1].availability)
            times_.sky = msDiff(a[1].value, a[0].value);
    }

    // Group B: solid draw + vegetation (slots 10-13). Slots 14-15 are the
    // retired water interval and are never written, so they are not read.
    QueryResult b[4] = {};
    const VkResult rB =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 10, 4, sizeof(b), b,
                              sizeof(b[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rB)) {
        if (b[0].availability && b[1].availability)
            times_.solidDraw = msDiff(b[1].value, b[0].value);
        if (b[2].availability && b[3].availability)
            times_.vegetation = msDiff(b[3].value, b[2].value);
    }

    // Group C: postprocess + imgui (slots 16-19).
    QueryResult c[4] = {};
    const VkResult rC =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 16, 4, sizeof(c), c,
                              sizeof(c[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rC)) {
        if (c[0].availability && c[1].availability)
            times_.postProcess = msDiff(c[1].value, c[0].value);
        if (c[2].availability && c[3].availability)
            times_.imgui = msDiff(c[3].value, c[2].value);
    }

    // Group E: video layer pass (slots 20-21). Marked on the main command
    // buffer around VideoRenderer::draw, which includes its own cull dispatch.
    QueryResult e[2] = {};
    const VkResult rE =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 20, 2, sizeof(e), e,
                              sizeof(e[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rE)) {
        times_.video = (e[0].availability && e[1].availability)
            ? msDiff(e[1].value, e[0].value) : 0.0f;
    }

    // Group D: SDF engine (slots 22-23).
    QueryResult d[2] = {};
    const VkResult rD =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 22, 2, sizeof(d), d,
                              sizeof(d[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rD)) {
        if (d[0].availability && d[1].availability)
            times_.sdf = msDiff(d[1].value, d[0].value);
    }

    // Group F: cull dispatch (24/25) + brush preview (26/27). Both intervals
    // are reset and written in their own command buffers.
    QueryResult f[4] = {};
    const VkResult rF =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 24, 4, sizeof(f), f,
                              sizeof(f[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rF)) {
        times_.cull = (f[0].availability && f[1].availability)
            ? msDiff(f[1].value, f[0].value) : 0.0f;
        times_.brush = (f[2].availability && f[3].availability)
            ? msDiff(f[3].value, f[2].value) : 0.0f;
    }

    // Group G: leaf cards (28/29) + tree impostors (30/31). Both are recorded
    // inside the solid color pass; their values are attribution only.
    QueryResult g[4] = {};
    const VkResult rG =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 28, 4, sizeof(g), g,
                              sizeof(g[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rG)) {
        times_.cards = (g[0].availability && g[1].availability)
            ? msDiff(g[1].value, g[0].value) : 0.0f;
        times_.impostors = (g[2].availability && g[3].availability)
            ? msDiff(g[3].value, g[2].value) : 0.0f;
    }

    // Group H: sparse surface-water / GPU-rain compute (slots 32-39):
    // ground bake, rain advect+collide, accumulate, redistribute.
    QueryResult h[8] = {};
    const VkResult rH =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 32, 8, sizeof(h), h,
                              sizeof(h[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rH)) {
        times_.surfaceWaterGround = (h[0].availability && h[1].availability)
            ? msDiff(h[1].value, h[0].value) : 0.0f;
        times_.surfaceWaterRain = (h[2].availability && h[3].availability)
            ? msDiff(h[3].value, h[2].value) : 0.0f;
        times_.surfaceWaterAccumulate = (h[4].availability && h[5].availability)
            ? msDiff(h[5].value, h[4].value) : 0.0f;
        times_.surfaceWaterRedistribute = (h[6].availability && h[7].availability)
            ? msDiff(h[7].value, h[6].value) : 0.0f;
        times_.surfaceWaterTotal = times_.surfaceWaterGround +
            times_.surfaceWaterRain + times_.surfaceWaterAccumulate +
            times_.surfaceWaterRedistribute;
    }

    // Octree split intervals: traversal (0/1), combined shading (2/3),
    // solid shading (4/5) and water shading (6/7). The sum is kept for the
    // compact UI/log column; gpuTotal adds traversal plus the solid pass
    // (which already contains shading, impostors and droplets).
    QueryResult o[8] = {};
    const VkResult rO =
        vkGetQueryPoolResults(app->getDevice(), pools_[frame], 0, 8, sizeof(o), o,
                              sizeof(o[0]),
                              VK_QUERY_RESULT_64_BIT |
                                  VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (queryReady(rO)) {
        times_.octreeTraversal = (o[0].availability && o[1].availability)
            ? msDiff(o[1].value, o[0].value) : 0.0f;
        times_.octreeShading = (o[2].availability && o[3].availability)
            ? msDiff(o[3].value, o[2].value) : 0.0f;
        times_.octreeSolidShade = (o[4].availability && o[5].availability)
            ? msDiff(o[5].value, o[4].value) : 0.0f;
        times_.octreeWaterShade = (o[6].availability && o[7].availability)
            ? msDiff(o[7].value, o[6].value) : 0.0f;
        times_.octreeMarch = times_.octreeTraversal + times_.octreeShading;
    }

    // Throttled console dump so slow frames are attributable from run.log.
    //
    // T12: benchmark runs keep the fixed every-32nd-frame cadence (the log
    // spread is part of the evidence), while ordinary runs print at most one
    // line per second. The >40 ms gate stays: this is a slow-frame signal, not
    // a per-frame log, and the printf family is measurable CPU on the frame
    // path.
    static const bool benchReport = std::getenv("VULKAN_BENCH_REPORT") != nullptr;
    static uint32_t printTick = 0;
    static bool havePrinted = false;
    static std::chrono::steady_clock::time_point lastPrint{};
    if ((++printTick & 0x1F) == 0) {
        const float total = times_.gpuTotal();
        if (total > 40.0f) {
            const auto now = std::chrono::steady_clock::now();
            const bool rateOk = benchReport || !havePrinted ||
                now - lastPrint >= std::chrono::seconds(1);
            if (rateOk) {
                havePrinted = true;
                lastPrint = now;
                std::cout << "[gpu] total=" << total
                          << " sky=" << times_.sky
                          << " solid=" << times_.solidDraw
                          << " veg=" << times_.vegetation
                          << " post=" << times_.postProcess
                          << " imgui=" << times_.imgui
                          << " octreeT=" << times_.octreeTraversal
                          << " octreeS=" << times_.octreeShading
                          << " sdf=" << times_.sdf
                          << " cull=" << times_.cull
                          << " brush=" << times_.brush
                          << " video=" << times_.video
                          << " cards=" << times_.cards
                          << " impostors=" << times_.impostors
                          << " sw_ground=" << times_.surfaceWaterGround
                          << " sw_rain=" << times_.surfaceWaterRain
                          << " sw_accum=" << times_.surfaceWaterAccumulate
                          << " sw_redist=" << times_.surfaceWaterRedistribute
                          << " fps=" << times_.fps << std::endl;
            }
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
    // Slots 4/5 and 6/7 are split solid/water shading attribution intervals;
    // retired slots 14/15 (raster water) and depth are deliberately absent:
    // their timestamps are never written, so naming them here would report
    // every frame as "idle" for those passes.
    static constexpr Interval intervals[] = {
        {"octree-traversal", 0, 1},
        {"octree-shading", 2, 3},
        {"octree-shade-solid", 4, 5},
        {"octree-shade-water", 6, 7},
        {"sky", 8, 9},
        {"solid", 10, 11},
        {"vegetation", 12, 13},
        {"post", 16, 17},
        {"imgui", 18, 19},
        {"video", 20, 21},
        {"sdf", 22, 23},
        {"cull", 24, 25},
        {"brush", 26, 27},
        {"cards", 28, 29},
        {"impostors", 30, 31},
        {"surface-water-ground", 32, 33},
        {"surface-water-rain", 34, 35},
        {"surface-water-accumulate", 36, 37},
        {"surface-water-redistribute", 38, 39},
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
