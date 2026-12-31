#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/world/scenes/BiomeForestAssets.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"

class HeightFunction;
class Octree;
struct LayerFoliage;

namespace sceneforest {

// Reports one (family, generation) unit as soon as it has finished stamping.
// `layerIndex` is the canonical treeLayerId() slot
// (`family * kGenerations + generation`), so a caller can attach the pair to
// the matching Layer and make that layer renderable while the remaining units
// still stamp. Both assets are non-null: units without a baked model or without
// placements are never reported.
//
// The callback runs on the thread that called build() (never concurrently with
// itself) and in completion order; with BuildSettings::prioritizeView set, the
// units nearest `preferredCenter` are completed and reported first.
using UnitCompleteCallback = std::function<void(
    size_t layerIndex, std::shared_ptr<LayerImpostor>,
    std::shared_ptr<LayerFoliage>)>;

// Builds the nine biome tree layers into `targetOctrees` (treeLayerId order:
// cork/eucalyptus/pine x young/mature/old). The placement uses `heightFunction`
// over `heightBounds` at `heightStep` and restricts trunks to `mapVolume`.
//
// When `rootSize > 0`, every target octree is reset to the cube
// (`rootMin`, `rootSize`) before stamping. That is the scene-forest path: the
// caller owns layers whose root must cover the whole terrain crop. With
// `rootSize == 0` the octrees keep their current root and grow around the
// stamps (the app-global Main forest).
//
// `cancel` may be null; when set, workers stop between units. `logName` labels
// the per-unit lines (for example "GlobalTrees" or "LisbonForest"), while
// `phaseName` labels the `[load] <phase> ...` timing lines.
//
// `onUnitComplete` may be null. When set, each stamped unit is reported while
// the far units are still running; the returned Assets are identical to the
// all-at-once path (same entries in the same slots, same instance count), so a
// caller can publish progressively and still use the return value as the final
// snapshot. When null, unit scheduling is the historical canonical order.
//
// The stamp phase starts up to one worker per (family, generation) unit by
// default (capped by the hardware thread count); VULKAN_TREE_STAMP_UNITS caps
// it further. Each unit logs its wall time, instance and node-stamp rates and
// its card count, followed by the phase's busy time and effective concurrency,
// so a load-time A/B can tell whether the cap or the unit tail is the limiter.
// The optional build-time card LOD (VULKAN_FOLIAGE_CARD_RANKS /
// VULKAN_FOLIAGE_CARD_LOD) caps the leaf ranks the workers emit; it is off by
// default and never changes the SDF stamp.
Assets build(const HeightFunction& heightFunction,
             const BoundingBox& heightBounds, float heightStep,
             const BoundingSphere& mapVolume,
             std::span<Octree* const> targetOctrees,
             const std::shared_ptr<BiomeTreeCache>& treeCache,
             const BuildSettings& settings, std::atomic<bool>* cancel,
             const char* logName, const char* phaseName,
             const glm::vec3& rootMin = glm::vec3(0.0f),
             float rootSize = 0.0f,
             const UnitCompleteCallback& onUnitComplete = {});

#ifdef BIOME_FOREST_BUILDER_TEST_SEAM
// Narrow CPU-only failure-injection seam for transactional unit stamping.
// Phase names: "before_transaction", "before_instance", "after_instance",
// "after_stamps". Returning false injects a deterministic operation failure at
// that point. Not compiled into production builds.
using UnitStampTestHook = std::function<bool(const char* phase,
                                             size_t unitIndex,
                                             size_t instanceIndex)>;
Assets buildWithTestSeam(const HeightFunction& heightFunction,
                         const BoundingBox& heightBounds, float heightStep,
                         const BoundingSphere& mapVolume,
                         std::span<Octree* const> targetOctrees,
                         const std::shared_ptr<BiomeTreeCache>& treeCache,
                         const BuildSettings& settings,
                         std::atomic<bool>* cancel,
                         const char* logName, const char* phaseName,
                         const glm::vec3& rootMin,
                         float rootSize,
                         const UnitCompleteCallback& onUnitComplete,
                         const UnitStampTestHook& testHook);
#endif

// One biome-forest build running on its own thread, so a scene loader can
// return from loadScene() and let the far units finish while the camera is
// live.
//
// Lifetime. The job owns its worker and joins it in stop()/the destructor; it
// captures no loader state. Every input is held by value or by a shared_ptr:
//   - Request::heightFunction and the OSM mask's owner (settingsOwner) stay
//     alive for the whole build, so a loader can destroy its locals as soon as
//     loadScene() returns;
//   - the target octrees are owned by the scene's shared Layer objects, which
//     LocalScene retires instead of destroying while work may reference them.
//
// Root reset. `Request::rootSize > 0` resets every target to
// `(rootMin, rootSize)` on the CALLER's thread inside launch(), before the
// worker exists. Octree::reset() is not synchronized against the renderer's
// shared table walk, so it has to run while the scene still counts as loading
// (before SceneManager marks the tab ready). build() is then called with
// `rootSize == 0` so the worker cannot repeat the reset.
//
// Completion. Each finished unit is reported through the build callback and
// queued for the owner; `waitForUnit()` blocks until one is queued or the
// build ended, `takeCompleted()` drains the queue and `finish()` joins the
// worker and returns the final Assets snapshot (identical to the synchronous
// build() result). Attaching a unit's assets to its Layer is the owner's job:
// the Layer asset setters are mutex-protected, and the host's per-frame asset
// sync plus the raymarch layer signature pick the change up, exactly like
// GlobalTrees' per-unit publish.
class SceneForestBuild {
public:
    // Everything the worker reads. `settings.forestMask`, when set, must point
    // into the object kept alive by `settingsOwner`.
    struct Request {
        std::shared_ptr<const HeightFunction> heightFunction;
        BoundingBox heightBounds;
        float heightStep = 1.0f;
        BoundingSphere mapVolume;
        // One octree per (family, generation) unit, in treeLayerId order.
        std::array<Octree*, kLayerCount> targets{};
        std::shared_ptr<BiomeTreeCache> treeCache;
        BuildSettings settings;
        // Keeps an object referenced by `settings` (the OSM ForestMask's
        // owner) alive for the whole build. Never dereferenced here.
        std::shared_ptr<const void> settingsOwner;
        const char* logName = "BiomeForest";
        const char* phaseName = "biome forest";
        glm::vec3 rootMin{0.0f};
        float rootSize = 0.0f;
    };

    // One unit as the owner attaches it. `index` is the canonical
    // treeLayerId() slot (`family * kGenerations + generation`); both assets
    // are non-null (units without a model or placements are never reported).
    struct CompletedUnit {
        size_t index = 0;
        std::shared_ptr<const LayerImpostor> impostor;
        std::shared_ptr<const LayerFoliage> foliage;
    };

    // Resets the target roots on the calling thread and starts the worker.
    static std::shared_ptr<SceneForestBuild> launch(Request request);

    ~SceneForestBuild();
    SceneForestBuild(const SceneForestBuild&) = delete;
    SceneForestBuild& operator=(const SceneForestBuild&) = delete;

    const std::array<Octree*, kLayerCount>& targets() const { return targets_; }
    const char* logName() const { return logName_; }
    std::chrono::steady_clock::time_point startedAt() const { return startedAt_; }

    // True once the worker returned (cancelled or finished).
    bool complete() const;
    // Blocks until a unit is queued or the build ended. Only one drain thread
    // may wait on one job.
    void waitForUnit();
    // Moves the units queued since the last call out of the job.
    std::vector<CompletedUnit> takeCompleted();
    // Joins the worker and returns the final snapshot. Blocks until the build
    // finishes when it is still running; safe to call once complete().
    Assets finish();
    // Cancels the remaining units and joins the worker. Idempotent; called by
    // the destructor and by the owner at shutdown/reset.
    void stop();

private:
    explicit SceneForestBuild(Request request);
    void start();
    void run();
    void joinWorker();

    // Guards the completion state; complete() is a const query.
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    // Serializes finish()/stop() so the worker is joined exactly once.
    std::mutex joinMutex_;
    Request request_;
    std::array<Octree*, kLayerCount> targets_{};
    const char* logName_ = "BiomeForest";
    std::chrono::steady_clock::time_point startedAt_{};
    std::thread worker_;
    std::vector<CompletedUnit> completed_;
    Assets assets_;
    bool finished_ = false;
    std::atomic<bool> cancel_{false};
};

// Implemented by a scene loader that hands its running forest to the host.
// LocalScene dynamic_casts the callback once, after loadScene() returns, and
// drains the job on a scene-owned thread: the loader only builds and returns,
// the scene attaches the units to its own layers.
class SceneForestLateBinding {
public:
    virtual ~SceneForestLateBinding() = default;
    // Transfers the still-running build, or returns null when the loader
    // attached everything before returning (disabled forest, or a build that
    // finished inside loadScene()).
    virtual std::shared_ptr<SceneForestBuild> takePendingSceneForest() = 0;
};

} // namespace sceneforest
