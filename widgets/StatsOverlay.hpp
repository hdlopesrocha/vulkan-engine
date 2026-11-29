#pragma once

#include <cstdint>
#include <vector>

#include <vulkan/vulkan.h>

class SceneRenderer;

namespace app {

// Plain data snapshot for the top-left performance overlay. No back-pointer
// into MyApp: the app fills the fields and the overlay only draws them.
struct StatsMemoryBudget {
    uint64_t flags = 0;
    uint64_t usage = 0;
    uint64_t budget = 0;
    uint64_t size = 0;
};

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
    uint64_t totalSubmitted = 0;
    std::vector<StatsMemoryBudget> memoryBudgets;
};

class StatsOverlay {
public:
    void render(const StatsOverlayData& data);
};

} // namespace app
