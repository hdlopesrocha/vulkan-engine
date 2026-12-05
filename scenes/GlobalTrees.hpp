#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <memory>
#include <thread>
#include <vector>

#include "../models/tree/foliage/FoliageSettings.hpp"
#include "../utils/Layer.hpp"

class Settings;
struct LayerFoliage;

// App-global procedural trees.
//
// The nine tree layers are owned by MyApp, not by a scene tab. Every
// LocalScene adopts the same Layer objects (dense ids 3..11), so switching or
// creating tabs never regenerates/bakes/re-stamps trees. The CPU build runs on
// a background thread started during setup: generation and impostor baking are
// parallel across the nine family/generation units, then each unit stamps its
// instances into its own octree in parallel. No GPU work happens here; MyApp
// publishes the finished assets on the main thread and marks the raymarch table
// dirty.
class GlobalTrees {
public:
    static constexpr size_t kLayerCount = 9;

    GlobalTrees();
    ~GlobalTrees();

    GlobalTrees(const GlobalTrees&) = delete;
    GlobalTrees& operator=(const GlobalTrees&) = delete;

    // The app-owned list, in treeLayerId() order (family * 3 + generation).
    const std::vector<std::shared_ptr<Layer>> &layers() const { return layers_; }

    // Starts the CPU build once. Reads only the foliage settings from
    // `settings`; tree counts and size caps come from the same VULKAN_TREE_*
    // environment overrides as the old Main loader.
    void start(const Settings &settings);

    // True once every worker joined; safe to call from the main thread.
    bool complete() const { return complete_.load(std::memory_order_acquire); }
    bool building() const { return running_.load(std::memory_order_acquire); }
    bool published() const { return published_.load(std::memory_order_acquire); }

    // Main thread: attaches the baked LayerImpostor/LayerFoliage assets to the
    // shared layers. Returns true on the first call after completion.
    bool publish();

    // Joins the build and stops every tree-layer octree pool. Call at shutdown
    // after the scene tabs are gone; the layers are shared.
    void stop();

private:
    struct Parameters {
        foliage::FoliageSettings foliage;
        size_t treesPerFamily = 36;
        float treeLeafSize = 0.0f;
        int treeNodeCap = 0;
        int treeClusterCap = 0;
        float treeFoliageSize = 0.0f;
    };

    void run(Parameters parameters);

    std::vector<std::shared_ptr<Layer>> layers_;
    std::array<std::shared_ptr<LayerImpostor>, kLayerCount> impostors_{};
    std::array<std::shared_ptr<LayerFoliage>, kLayerCount> foliage_{};
    std::thread thread_;
    // Set in start(), read after complete_ is published to report the time
    // from build start to the main-thread asset publish (Phase 0 L7).
    std::chrono::steady_clock::time_point startedAt_{};
    std::atomic<bool> complete_{false};
    std::atomic<bool> published_{false};
    std::atomic<bool> running_{false};
    // Set by stop() so a build still in flight abandons the remaining units
    // instead of blocking app shutdown for the full stamp phase.
    std::atomic<bool> cancel_{false};
};
