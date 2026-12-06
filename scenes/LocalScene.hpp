#pragma once

#include "Scene.hpp"
#include "../space/Octree.hpp"
#include "../utils/RaymarchBuildMode.hpp"
#include "../utils/RaymarchDirtyRegion.hpp"
#include "types/Settings.hpp"
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

class LocalScene : public Scene {
public:
    ThreadPool threadPool;

public:
    LocalScene();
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
    const std::vector<std::shared_ptr<Layer>>& globalLayers() const {
        return globalLayers_;
    }

    // Explicitly stop all thread pools (LocalScene + every layer Octree).
    // Must be called before any objects captured by enqueued tasks are destroyed.
    void stopPools();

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
    void loadScene(SceneLoaderCallback& callback, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers) override;
    void reemitLayer(Layer& layer, const Octree::OctreeNodeDataHandler& updateHandler) override;
    void invalidateTessellationCache(Layer& layer) override;
    void save(const std::string& filePath, const Settings* settings = nullptr);
    void load(const std::string& filePath, Settings* settings = nullptr);
    void load(const std::string& filePath, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers, Settings* settings = nullptr);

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

    std::vector<std::shared_ptr<Layer>> layers_;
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
    mutable std::mutex layersMutex_;
    // Last-tessellated version per emitting node. buildChunkTopology skips a
    // revision that is already resident on the GPU; node versions only bump in
    // the change walk (edits), so a matching version means the mesh is current.
    std::mutex emittedMutex_;
    std::unordered_map<uintptr_t, uint32_t> emittedVersion_;
};
