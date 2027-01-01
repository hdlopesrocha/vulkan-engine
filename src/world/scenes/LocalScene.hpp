#pragma once

#include "src/world/scenes/Scene.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/raymarch/RaymarchBuildMode.hpp"
#include "src/geometry/octree/raymarch/RaymarchDirtyRegion.hpp"
#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/residency/ChunkResidencyConfig.hpp"
#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"
#include "src/core/settings/Settings.hpp"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace sceneforest {
class SceneForestBuild;
}

class MemoryBudgetController;

class LocalScene : public Scene {
public:
    ThreadPool threadPool;

    // Loader-side raymarch root budget. The table's shader root array is
    // OctreeRaymarchRenderer::SHADER_MAX_ROOTS (32, a Vulkan constant the
    // Vulkan-free scene cannot include). loadScene() counts the layers that can
    // become table roots and warns as the budget fills, so adding a landmark
    // cannot silently exceed the root table. Keep the two constants below in
    // sync with the renderer/shader (RM_MAX_ROOTS).
    static constexpr size_t kSceneRootBudget = 32;
    // Mirror of OctreeRaymarchRenderer::SHADER_MAX_ROOTS. A scene above it
    // still loads but the renderer refuses the table revision.
    static constexpr size_t kRendererRootLimit = 32;
    static_assert(kSceneRootBudget <= kRendererRootLimit,
                  "the scene root budget must not exceed the renderer/shader "
                  "root limit (raise RM_MAX_ROOTS and kRendererRootLimit "
                  "together)");

public:
    explicit LocalScene(MemoryBudgetController* memoryBudget = nullptr);
    ~LocalScene();

    // ── Scene dynamic-layer interface ──
    // Layers are heap-allocated and shared: a worker task keeps its octree
    // alive after the layer is removed from the list.
    Layer* layerAt(size_t index) override;
    const Layer* layerAt(size_t index) const override;
    Layer* findLayer(Layer::Id id) override;
    const Layer* findLayer(Layer::Id id) const override;
    size_t layerCount() const override;
    Layer* addLayer(const std::string& name, LayerRendererType renderer) override;
    // Appends a layer with an explicit id. Used for the scene-local biome
    // forest, which must keep the stable tree ids 3..11 (family gates, grass
    // exclusion and saved-scene layout all key off them). Returns nullptr when
    // the id already exists.
    Layer* addLayerWithId(Layer::Id id, const std::string& name,
                          LayerRendererType renderer);
    bool removeLayer(Layer& layer) override;
    lighting::LightCollection& lights() override { return lights_; }
    const lighting::LightCollection& lights() const override { return lights_; }
    SceneEnvironment& environment() override { return environment_; }
    const SceneEnvironment& environment() const override { return environment_; }
    size_t globalLayerCount() const override;
    Layer* globalLayerAt(size_t index) override;
    const Layer* globalLayerAt(size_t index) const override;

    // Appends MyApp-owned layers shared by every scene (the global tree
    // layers). They keep their dense reserved ids (3..11) at positions 3..11
    // and are skipped by resetAllLayers(), stopPools(), save() and removeLayer().
    // Idempotent; call before adding user layers.
    void addGlobalLayers(const std::vector<std::shared_ptr<Layer>>& layers);
    // Drops the app-global layers from this scene only. The shared Layer
    // objects stay alive in GlobalTrees, so other tabs keep their forest; the
    // next local layer resumes at the first tree id.
    void removeGlobalLayers();

    // Explicitly stop all thread pools (LocalScene + every layer Octree).
    // Must be called before any objects captured by enqueued tasks are destroyed.
    void stopPools();

    // App-wide central memory budget controller (Task 27). Existing layer
    // octrees and every later addLayer/load octree share this controller;
    // null restores per-octree private controllers.
    void setMemoryBudgetController(MemoryBudgetController* controller);
    MemoryBudgetController* memoryBudgetController() const {
        return memoryBudgetController_;
    }

    ChunkTopologyStatus buildChunkTopology(Layer& layer, OctreeNodeData& data, uint8_t chunkLod,
                                           uint32_t version, OctreeTopologyInput& out) override;
    void commitChunkTopology(Layer& layer, uintptr_t emittingNodeId, uint32_t version) override;
    bool buildSdfRegionTable(Layer& layer, const glm::vec3& min, const glm::vec3& max,
                             std::vector<OctreeGpuNode>& out, size_t maxNodes) override;
    bool buildRaymarchTable(OctreeRaymarchTable& out, size_t maxNodes) override;
    // Incremental revision: `out` must already contain the CURRENT published
    // table (the caller copies it into the ping-pong build target). Rebuilds
    // only `dirty.layer`'s contiguous BFS slice, splices it into the node
    // vector, patches the absolute child bases of every shifted node and the
    // following layer root indices, and returns Incremental. Any precondition
    // or cap problem (see OctreeRaymarchTable::incrementalSafe) falls back to
    // buildRaymarchTable and returns Full. The result is byte-identical to a
    // full rebuild of the same scene state (verified under
    // VULKAN_RAYMARCH_VERIFY=1).
    RaymarchBuildMode buildRaymarchTableIncremental(OctreeRaymarchTable& out,
                                                    size_t maxNodes,
                                                    const RaymarchDirtyRegion& dirty);
    // One table pass. The wrapper retries with a per-layer budget when the
    // global cap prunes a layer; uniform==true keeps every layer inside
    // `perLayerBudget` nodes and reports any layer that still does not fit.
    //
    // The pass builds one detached slice per eligible layer on the scene's
    // ThreadPool (concurrency capped by VULKAN_TABLE_BUILD_UNITS, default
    // min(layers, hardware threads)), stitches the slices together in layer
    // order and rebases their absolute child links as it appends. The result
    // is byte-identical to the serial walk; a unit failure joins every worker
    // and rethrows, so a partially built table is never returned.
    bool buildRaymarchTablePass(OctreeRaymarchTable& out, size_t maxNodes,
                                size_t perLayerBudget, bool uniform,
                                bool& overflow, size_t& eligibleLayerCount);
    void requestSDFCubes(Layer& layer, OctreeNodeData &data, const SdfCubeCallback& callback, ThreadPool* poolOverride = nullptr) override;
    void requestBoundingBoxes(Layer& layer, OctreeNodeData &data, const BBoxCallback& callback, ThreadPool* poolOverride = nullptr) override;
    bool isNodeUpToDate(Layer& layer, OctreeNodeData &data, uint version) override;
    int maxChunkLod(const Layer& layer, float minSize) const override;
    glm::vec3 lodRootMin(const Layer& layer) const override;
    float lodRootSize(const Layer& layer) const override;
    void loadScene(SceneContentBuilder& callback, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers) override;
    void reemitLayer(Layer& layer, const Octree::OctreeNodeDataHandler& updateHandler) override;
    void invalidateTessellationCache(Layer& layer) override;
    // Execute fn while one shared treeMutex for layer is held. Nested
    // requestSDFCubes/requestBoundingBoxes/reemitLayer calls on the same thread
    // recognize the held lock and do not reacquire a reader lock (avoids a
    // writer-waiting recursive-reader deadlock while keeping raw pointers valid).
    void withLayerTreeReadLock(Layer& layer, const std::function<void()>& fn);
    void save(const std::string& filePath, const Settings* settings = nullptr);
    void load(const std::string& filePath, Settings* settings = nullptr);
    void load(const std::string& filePath, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers, Settings* settings = nullptr);

    // V5 bundles deserialize the complete scene weather document on the
    // content thread. The main thread takes it here after the build join, so
    // the live WeatherSystem is replaced outside frame recording (and without a
    // concurrent read of the outgoing scene environment).
    bool takeLoadedEnvironment(SceneEnvironment& out);

    // V8 bundles carry the app's SurfaceEffectStore document as an opaque,
    // versioned JSON string. The host serializes it before save() (and can
    // restore it on the main thread after contentLoadFinished()).
    void setSurfaceEffectDocument(std::string document) {
        surfaceEffectDocument_ = std::move(document);
    }
    bool takeLoadedSurfaceEffectDocument(std::string& out);

    // Monotonic counter bumped once when the late-bound forest batch is
    // attached. The host mixes this into the raymarch layer signature so the
    // table picks the background-stamped tree octrees up; without it the
    // layer-list signature does not change and the terrain table never sees the
    // forest. The near unit's cards/impostors attach immediately, but the SDF
    // table waits for the batch so the rebuild does not compete with the still
    // running stamp (the measured 500 ms frame class).
    std::uint64_t sceneForestRevision() const {
        return sceneForestRevision_.load(std::memory_order_acquire);
    }

    // ── Optional persistence-aware chunk residency (Phase 4, default off) ──
    // Explicit opt-in sidecar manager at the LocalScene ownership boundary.
    // Only scene-local non-Video layers are eligible; global layers are never
    // unloaded by this manager. No manager exists until enableChunkResidency()
    // succeeds with a supplied store/config, so existing scene behaviour is
    // unchanged by default.
    ChunkResult enableChunkResidency(const ChunkResidencyConfig& config,
                                     MemoryBudgetController* controller = nullptr);
    void shutdownChunkResidency();
    bool chunkResidencyEnabled() const { return chunkResidency_ != nullptr; }
    ChunkResidencyManager* chunkResidency() { return chunkResidency_.get(); }
    const ChunkResidencyManager* chunkResidency() const {
        return chunkResidency_.get();
    }
    // Registers one chunk of a scene-local non-Video layer; returns
    // UnsupportedOperation for global/Video layers or when residency is off.
    ChunkResult registerChunkInLayer(Layer& layer, const ChunkKey& key);
    // Explicit main-thread maintenance/completion polling (no frame-loop
    // requirement; callers opt in). Returns UnsupportedOperation when off.
    ChunkResult pollChunkResidency();

    // Phase 5 CPU-only scene content epoch. Bumped whenever chunk residency
    // changes the live subtree set (page-out/page-in reservation, completion,
    // pointer-cache invalidation or whole-tree reset). Asynchronous raymarch
    // and scene-view builders capture it and reject stale publication.
    std::uint64_t chunkContentEpoch() const {
        return chunkContentEpoch_.load(std::memory_order_acquire);
    }
    std::uint64_t bumpChunkContentEpoch() {
        return chunkContentEpoch_.fetch_add(1, std::memory_order_acq_rel) + 1u;
    }
    void invalidateChunkPointerCaches() {
        invalidateTessellationCacheForAllLayers();
    }
    // Whole-tree coherent read/write operations (save, export, undo restore).
    // The gate provider returns Pending while wholeTreeOperationActive().
    void beginWholeTreeOperation() {
        wholeTreeReaders_.fetch_add(1, std::memory_order_acq_rel);
    }
    void endWholeTreeOperation() {
        wholeTreeReaders_.fetch_sub(1, std::memory_order_acq_rel);
    }
    bool wholeTreeOperationActive() const {
        return wholeTreeReaders_.load(std::memory_order_acquire) != 0u;
    }

    // Reset every layer octree (used by MyApp::resetSceneState).
    void resetAllLayers();

    // Forget a node's tessellation record when it is deleted (the node memory
    // may be reused; the stale entry could otherwise suppress a re-tessellation
    // of the new occupant).
    void noteDeletedNode(uintptr_t nodeId);

private:
    // addLayer/addLayerWithId lock layersMutex_ and delegate here.
    Layer* addLayerLocked(Layer::Id id, const std::string& name,
                          LayerRendererType renderer);

    // ── Scene-local forest late binding (Lisbon/Madeira) ──
    // loadScene() hands the loader's still-running forest to the drain below.
    // The loader never touches a Layer: it only starts the build and returns.
    void startSceneForestDrain(
        std::shared_ptr<sceneforest::SceneForestBuild> build);
    // Drain thread body: attaches the first finished unit as soon as it lands
    // (the near-first order makes that the nearest family) and batches the rest
    // when the build ends, so the far content costs one more raymarch revision
    // instead of one per family. Reconciles with the final Assets snapshot.
    void drainSceneForest(std::shared_ptr<sceneforest::SceneForestBuild> build);
    // Attaches one unit to the layer that owns `target`. Returns false when the
    // layer was removed after loadScene(): the unit is dropped instead of being
    // attached to a foreign octree.
    bool attachSceneForestUnit(const std::shared_ptr<sceneforest::SceneForestBuild>& build,
                               size_t slot,
                               const std::shared_ptr<const LayerImpostor>& impostor,
                               const std::shared_ptr<const LayerFoliage>& foliage);
    // Cancels the remaining units and joins the drain + builder threads.
    // Idempotent; called from loadScene/load/resetAllLayers/stopPools and the
    // destructor so no worker can outlive the layers it stamps.
    void stopSceneForestDrain();
    // Logs the loader-side raymarch root budget (T7): counts the layers that can
    // become table roots, errors above the root table limit and warns at 80%.
    void verifySceneRootBudget() const;
    void clearPendingEnvironment();

    // Scene-owned lighting. Replaced as a whole by SceneLightPresets on scene
    // creation/type change and by a V4 bundle load; never shared between tabs.
    lighting::LightCollection lights_;
    SceneEnvironment environment_;
    // A V5 file load parses the weather document off-thread here; MyApp takes
    // it on the main thread after the build join (see takeLoadedEnvironment).
    std::mutex pendingEnvironmentMutex_;
    std::unique_ptr<SceneEnvironment> pendingEnvironment_;
    // App-provided SurfaceEffectStore document written by the next V8 save.
    std::string surfaceEffectDocument_;
    // Parsed V8 document, consumed on the main thread after load.
    std::string pendingLoadedSurfaceEffectDocument_;
    bool hasPendingLoadedSurfaceEffectDocument_ = false;
    std::vector<std::shared_ptr<Layer>> layers_;
    // Non-owning app-wide Task 27 memory budget controller shared by every
    // layer octree created or loaded by this scene.
    MemoryBudgetController* memoryBudgetController_ = nullptr;
    // MyApp-owned shared layers, also present in layers_. Kept separately for
    // save/reset/stop filtering and for the Layers widget's global section.
    std::vector<std::shared_ptr<Layer>> globalLayers_;
    // Stable ids, never reused (the wire protocol and GPU layer-state arrays
    // key on them, and a removed layer's pending work must stay distinct from
    // a new layer appended at the same list position).
    Layer::Id nextLayerId_ = 0;
    // Removed layers stay alive until the next controlled reset: a worker
    // thread may still hold the Layer* it resolved for an in-flight chunk
    // build, and destroying the object under it would be a use-after-free.
    // MyApp joins its tessellation threads before resetAllLayers().
    std::vector<std::shared_ptr<Layer>> retiredLayers_;
    std::unique_ptr<ChunkResidencyManager> chunkResidency_;
    mutable std::mutex layersMutex_;
    void invalidateTessellationCacheForAllLayers();
    // Last-tessellated version per emitting node. buildChunkTopology skips a
    // revision that is already resident on the GPU; node versions only bump in
    // the change walk (edits), so a matching version means the mesh is current.
    std::mutex emittedMutex_;
    std::unordered_map<uintptr_t, uint32_t> emittedVersion_;
    // Monotonic content epoch and whole-tree read/write operation counter used
    // by the Phase 5 coordination bridge (CPU-only, no Vulkan types).
    std::atomic<std::uint64_t> chunkContentEpoch_{1};
    std::atomic<std::uint32_t> wholeTreeReaders_{0};
    // The scene-local forest build still running after loadScene() returned.
    // sceneForest_ is the job (shared with the drain thread); it is cleared
    // when the drain finishes. stopSceneForestDrain() serializes through the
    // mutex so the content thread, the main thread and the drain cannot race.
    mutable std::mutex sceneForestMutex_;
    std::shared_ptr<sceneforest::SceneForestBuild> sceneForest_;
    std::thread sceneForestThread_;
    // Bumped once when the late-bound forest batch is attached. Read by the
    // host's raymarch signature; atomic because the drain thread writes it
    // while the render thread reads it.
    std::atomic<std::uint64_t> sceneForestRevision_{0};
    // Serializes start/stop so the drain thread is joined exactly once even if
    // a reset and a shutdown race; never taken by the drain thread.
    std::mutex sceneForestJoinMutex_;
};
