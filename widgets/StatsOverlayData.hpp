#pragma once

#include <cstdint>
#include <vector>

#include "StatsMemoryBudget.hpp"

class SceneRenderer;

namespace app {

// Plain data snapshot for the top-left performance overlay. No back-pointer
// into MyApp: the app fills the fields and the overlay only draws them.
struct StatsOverlayData {
    SceneRenderer* renderer = nullptr;
    uint32_t loadedTextureLayers = 0;
    float sceneTabBarHeight = 0.0f;
    bool profiling = false;
    bool* sdfProfiling = nullptr;

    float depthPrepass = 0.0f;
    float sky = 0.0f;
    float solidDraw = 0.0f;
    float vegetation = 0.0f;
    float water = 0.0f;
    float postProcess = 0.0f;
    float imgui = 0.0f;
    float sdf = 0.0f;
    float sdfCpu = 0.0f;
    float octreeMarch = 0.0f;
    float fps = 0.0f;
    float cpuUpdate = 0.0f;
    float cpuRecord = 0.0f;
    // T6 cpu_record sub-timers (attribution inside cpuRecord).
    float cpuRecordCull = 0.0f;
    float cpuRecordUbo = 0.0f;
    float cpuRecordDesc = 0.0f;
    float cpuRecordBarrier = 0.0f;
    uint64_t totalSubmitted = 0;
    std::vector<StatsMemoryBudget> memoryBudgets;
};

} // namespace app
