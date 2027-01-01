#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "src/core/settings/FoliageSettings.hpp"
#include "src/world/layers/Layer.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"

namespace sceneforest {
class BiomeTreeCache;
}

class Settings;
struct LayerFoliage;

// App-global procedural trees.
//
// The nine tree layers are owned by MyApp, not by a scene tab. Every
// LocalScene adopts the same Layer objects (dense ids 3..11), so switching or
// creating tabs never regenerates/bakes/re-stamps trees. The CPU build runs on
// a background thread started during setup: generation and impostor baking are
// parallel across the nine family/generation units, then each unit stamps its
// instances into its own octree in parallel. No GPU work happens here.
//
// Units are built near-first and published as they finish: the build callback
// attaches a unit's impostor/leaf-card assets to its shared Layer and enables
// it while the far units still stamp, so the host's existing per-frame asset
// sync and raymarch signature can show the near families before the whole
// forest is done. publish() remains the final, main-thread completion step (and
// re-attaches idempotently anything the callback already published). MyApp
// publishes the finished assets from postSubmit and marks the raymarch table
// dirty.
class MaterialVegetationContext;

class MemoryBudgetController;

class GlobalTrees {
public:
    static constexpr size_t kLayerCount = 9;

    explicit GlobalTrees(
        std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {},
        MemoryBudgetController* memoryBudget = nullptr);
    ~GlobalTrees();

    GlobalTrees(const GlobalTrees&) = delete;
    GlobalTrees& operator=(const GlobalTrees&) = delete;

    // The app-owned list, in treeLayerId() order (family * 3 + generation).
    const std::vector<std::shared_ptr<Layer>> &layers() const { return layers_; }

    // Starts the CPU build once for the Main tab. Reads only the foliage
    // settings from `settings`; Main uses a uniform 32 m candidate lattice
    // with a 5,000/family authored cap (15,000 trees), reduced further by
    // memorySafeTreesPerFamily() when the host does not have enough free RAM.
    // Open World/Dynamic Materials build scene-local forests on their own
    // OpenWorldSurface heightmap instead.
    // Tree counts and size caps still come from the same VULKAN_TREE_*
    // environment overrides; an explicit VULKAN_TREES_PER_FAMILY bypasses the
    // host-memory guard. The units are ordered
    // near-first from the Main framing point (the map origin: the app-global
    // forest has no loader camera of its own) and each finished unit is
    // published as it completes. VULKAN_TREE_NO_PROGRESSIVE_PUBLISH restores
    // the single post-completion publish (same content, same final state) for
    // captures that must not depend on when a unit finished.
    void start(const Settings &settings);
    // Material-driven vegetation context used by the next build (owned by the
    // app; must outlive the build thread). Null keeps the legacy material gate.
    void setVegetationContext(const MaterialVegetationContext* context) {
        vegetationContext_ = context;
    }

    // True once every worker joined; safe to call from the main thread.
    bool complete() const { return complete_.load(std::memory_order_acquire); }
    bool building() const { return running_.load(std::memory_order_acquire); }
    bool published() const { return published_.load(std::memory_order_acquire); }

    // Main thread: attaches the baked LayerImpostor/LayerFoliage assets to the
    // shared layers. Units the build callback already published are attached
    // again idempotently, so the final state is the same as the all-at-once
    // path. Returns true on the first call after completion.
    bool publish();

    // Joins the build and stops every tree-layer octree pool. Call at shutdown
    // after the scene tabs are gone; the layers are shared.
    void stop();

private:
    void run(sceneforest::BuildSettings settings, bool progressive);

    // Build thread: stores one finished unit's assets and attaches them to its
    // shared layer immediately. The Layer asset setters are mutex-protected, so
    // the main thread's per-frame sync sees either the old or the new asset,
    // never a torn one; the unit's octree is quiescent by the time this runs.
    void publishUnit(size_t index, std::shared_ptr<LayerImpostor> impostor,
                     std::shared_ptr<LayerFoliage> foliage);

    std::shared_ptr<sceneforest::BiomeTreeCache> treeCache_;
    std::vector<std::shared_ptr<Layer>> layers_;
    std::array<std::shared_ptr<LayerImpostor>, kLayerCount> impostors_{};
    std::array<std::shared_ptr<LayerFoliage>, kLayerCount> foliage_{};
    std::thread thread_;
    // Set in start(), read after complete_ is published to report the time
    // from build start to the main-thread asset publish (Phase 0 L7).
    std::chrono::steady_clock::time_point startedAt_{};
    std::atomic<bool> complete_{false};
    std::atomic<bool> published_{false};
    const MaterialVegetationContext* vegetationContext_ = nullptr;
    std::atomic<bool> running_{false};
    // Set by stop() so a build still in flight abandons the remaining units
    // instead of blocking app shutdown for the full stamp phase.
    std::atomic<bool> cancel_{false};
    // Guards impostors_/foliage_ and the Layer attach so the per-unit build
    // callback and the main-thread publish() cannot interleave.
    std::mutex publishMutex_;
};
