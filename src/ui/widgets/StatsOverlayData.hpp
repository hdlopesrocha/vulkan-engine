#pragma once

#include <cstdint>
#include <vector>

#include "src/core/memory/GpuMemoryAccounting.hpp"
#include "src/core/memory/MemoryAccountingSnapshot.hpp"
#include "src/ui/widgets/StatsMemoryBudget.hpp"
#include "src/ui/widgets/StatsOctreeMemory.hpp"

class SceneRenderer;

// Plain data snapshot for the profiling and stats widgets. No back-pointer
// into MyApp: the app fills the fields and the widgets only draw them.
struct StatsOverlayData {
    SceneRenderer* renderer = nullptr;
    uint32_t loadedTextureLayers = 0;
    float sceneTabBarHeight = 0.0f;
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
    // Task 27 central memory budget snapshot (CPU/GPU accounting, pressure,
    // admission/eviction counters, regions/caches) and active-scene octree
    // pool/capacity rows. Filled from MyApp's MemoryBudgetController; no
    // MyApp back-pointer crosses into the widget.
    bool memorySnapshotValid = false;
    MemoryAccountingSnapshot memorySnapshot;
    GpuMemoryAccounting::Snapshot gpuMemorySnapshot;
    std::vector<StatsOctreeMemory> octreeMemory;
};

