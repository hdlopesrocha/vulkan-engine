#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/world/scenes/SceneLayerStatistics.hpp"

class Scene;

// Snapshot of the active scene's runtime resource usage. Collects per-layer
// octree node counts/memory, impostor/foliage asset memory, process resident
// memory and optional GPU heap budget figures (filled by the host before
// writing the export stats document).
class SceneStatistics {
public:
    bool valid = false;
    std::string sceneType;
    uint64_t octreeNodes = 0;
    uint64_t octreeMemoryBytes = 0;
    uint64_t octreeReservedBytes = 0;
    uint64_t octreeUsedBytes = 0;
    uint64_t octreeSharedBytesSaved = 0;
    uint64_t octreeBudgetDeniedCount = 0;
    std::string memoryDiagnosticsJson;
    uint64_t impostorMemoryBytes = 0;
    uint64_t foliageMemoryBytes = 0;
    uint64_t processMemoryBytes = 0;
    uint64_t gpuMemoryUsageBytes = 0;
    uint64_t gpuMemoryBudgetBytes = 0;
    std::vector<SceneLayerStatistics> layers;

    static SceneStatistics collect(const Scene& scene);
    static uint64_t residentMemoryBytes();

    void setGpuMemory(uint64_t usageBytes, uint64_t budgetBytes) {
        gpuMemoryUsageBytes = usageBytes;
        gpuMemoryBudgetBytes = budgetBytes;
    }
};
