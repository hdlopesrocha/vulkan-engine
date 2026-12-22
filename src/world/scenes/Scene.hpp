#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>
#include <array>
#include <functional>
#include <string>
#include <cstdint>
#include <cstddef>
#include "src/core/math/geometry/Geometry.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNodeData.hpp"
#include "src/geometry/octree/topology/OctreeTopologyTypes.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/scenes/SceneEnvironment.hpp"
#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfCompressionStats.hpp"

// Dynamic scene layers: each Scene owns a list of Layer objects, and each
// Layer owns its octree + renderer selection (src/world/layers/Layer.hpp). Layer ids are
// stable keys for the wire protocol / GPU state arrays; layer POSITIONS are
// the list order (layerAt).
#include "src/world/layers/Layer.hpp"

constexpr Layer::Id LAYER_OPAQUE = 0;
constexpr Layer::Id LAYER_TRANSPARENT = 1;
// Third default layer created by LocalScene (video-textured chunks).
constexpr Layer::Id LAYER_VIDEO = 2;

// Global biome tree layers: three families x three generations, each with its
// own generated tree and baked impostor atlas. MyApp/GlobalTrees owns them and
// every scene tab shares the same Layer objects. LAYER_TREES is the first cork
// layer for saved-scene compatibility and existing callers.
constexpr size_t kTreeFamilyCount = 3;
constexpr size_t kTreeGenerations = 3;
constexpr Layer::Id LAYER_TREES = 3;              // Cork Oak - Young
constexpr Layer::Id LAYER_CORK_YOUNG = 3;
constexpr Layer::Id LAYER_CORK_MIDDLE_AGED = 4;
constexpr Layer::Id LAYER_CORK_OLD = 5;
constexpr Layer::Id LAYER_EUCALYPTUS_YOUNG = 6;
constexpr Layer::Id LAYER_EUCALYPTUS_MATURE = 7;
constexpr Layer::Id LAYER_EUCALYPTUS_OLD = 8;
constexpr Layer::Id LAYER_PINE_YOUNG = 9;
constexpr Layer::Id LAYER_PINE_MATURE = 10;
constexpr Layer::Id LAYER_PINE_OLD = 11;
constexpr Layer::Id LAYER_TREES_LAST = LAYER_PINE_OLD;

constexpr Layer::Id treeLayerId(size_t family, size_t generation) {
    return LAYER_TREES + static_cast<Layer::Id>(family * kTreeGenerations + generation);
}
constexpr bool isTreeLayer(Layer::Id id) {
    return id >= LAYER_TREES && id <= LAYER_TREES_LAST;
}
constexpr size_t treeFamilyOfLayer(Layer::Id id) {
    return static_cast<size_t>(id - LAYER_TREES) / kTreeGenerations;
}

// Scene-local desert plant layers: four plant families x two generations,
// owned by the Desert scene loader (never global; Main adopts only the tree
// range 3..11; other terrain scenes build scene-local tree layers in the same
// id range). The reserved ids sit after the Lisbon landmark range
// (12..16) so the two scene-local groups never collide.
constexpr size_t kPlantFamilyCount = 4;
constexpr size_t kPlantGenerations = 2;
constexpr Layer::Id LAYER_PLANTS = 17;
constexpr Layer::Id LAYER_PLANTS_LAST =
    LAYER_PLANTS + static_cast<Layer::Id>(kPlantFamilyCount * kPlantGenerations) - 1;

constexpr Layer::Id plantLayerId(size_t family, size_t generation) {
    return LAYER_PLANTS +
           static_cast<Layer::Id>(family * kPlantGenerations + generation);
}
constexpr bool isPlantLayer(Layer::Id id) {
    return id >= LAYER_PLANTS && id <= LAYER_PLANTS_LAST;
}
constexpr size_t plantFamilyOfLayer(Layer::Id id) {
    return static_cast<size_t>(id - LAYER_PLANTS) / kPlantGenerations;
}
constexpr size_t plantGenerationOfLayer(Layer::Id id) {
    return static_cast<size_t>(id - LAYER_PLANTS) % kPlantGenerations;
}

#include "src/world/scenes/SceneContentBuilder.hpp"

// Forward declaration: optional pools may be supplied to the debug/SDF walks
// so a caller (e.g. brush editing) does not serialize on the scene pool.
class ThreadPool;
// CPU-owned raymarch node table (src/geometry/octree/raymarch/OctreeRaymarchTable.hpp). Declared here
// only as an output reference so this interface stays independent of the GPU
// renderer.
class OctreeRaymarchTable;

class Scene {

public:
    Scene();
    virtual ~Scene();

    // ── Dynamic layer list ──
    // Positional access (0..layerCount()-1). Null when out of range, so a UI
    // loop can iterate without racing a concurrent remove.
    virtual Layer* layerAt(size_t index) = 0;
    virtual const Layer* layerAt(size_t index) const = 0;
    // Stable-id access (wire protocol, settings, renderer state).
    virtual Layer* findLayer(Layer::Id id) = 0;
    virtual const Layer* findLayer(Layer::Id id) const = 0;
    virtual size_t layerCount() const = 0;
    virtual Layer* addLayer(const std::string& name, LayerRendererType renderer) = 0;
    virtual bool removeLayer(Layer& layer) = 0;

    // ── Scene-owned lighting ──
    // Every Scene document owns exactly one independent collection. Renderers
    // and the Light widget obtain lighting only through the active scene;
    // there is no global light collection. The collection survives scene
    // switching, is replaced by a scene load and is serialized with the scene.
    virtual lighting::LightCollection& lights() = 0;
    virtual const lighting::LightCollection& lights() const = 0;

    // Scene-owned weather/environment document (weather system state plus the
    // authored sky/cloud/atmosphere/water/wind blocks). Independent per Scene.
    virtual SceneEnvironment& environment() = 0;
    virtual const SceneEnvironment& environment() const = 0;

    // Per-scene SDF compression configuration and latest statistics. Persisted
    // by LocalScene's scene bundle (V7) and exported in the Blender sidecar so
    // each scene independently chooses its representation and error/LOD policy.
    SdfCompressionConfig& sdfCompression() { return sdfCompressionConfig_; }
    const SdfCompressionConfig& sdfCompression() const { return sdfCompressionConfig_; }
    void setSdfCompression(const SdfCompressionConfig& config) {
        sdfCompressionConfig_ = config;
        sdfCompressionConfig_.sanitize();
        ++sdfCompressionRevision_;
    }
    // Called after mutating the mutable config reference in place (the UI
    // widget edits it directly): sanitizes and bumps the revision so the
    // renderer repacks/re-uploads the compressed GPU table.
    void markSdfCompressionChanged() {
        sdfCompressionConfig_.sanitize();
        ++sdfCompressionRevision_;
    }
    uint64_t sdfCompressionRevision() const { return sdfCompressionRevision_; }
    const SdfCompressionStats& sdfCompressionStats() const { return sdfCompressionStats_; }
    void setSdfCompressionStats(const SdfCompressionStats& stats) {
        sdfCompressionStats_ = stats;
    }

    // Live compressed layer documents keyed by Layer::Id (V7 loads, UI layer
    // analysis and save). The renderer maps them to raymarch roots; the
    // original octrees remain the exact fallback. The document revision lets
    // the host detect changes without scanning every document each frame.
    void setCompressedLayerDocuments(std::vector<Layer::Id> ids,
                                     std::vector<SdfCompressedOctree> docs);
    void clearCompressedLayerDocuments();
    const std::vector<SdfCompressedOctree>& compressedLayers() const {
        return compressedLayers_;
    }
    const std::vector<Layer::Id>& compressedLayerIds() const {
        return compressedLayerIds_;
    }
    uint64_t compressedDocumentRevision() const {
        return compressedDocumentRevision_;
    }

    // App-owned layers shared by every scene (the procedural tree layers).
    // They appear in the positional list as well; this accessor exposes only
    // that subset so the Layers widget can group them. Scenes without globals
    // return 0 / null. Global layers reject removal and are skipped by
    // per-scene reset, save and pool shutdown.
    virtual size_t globalLayerCount() const { return 0; }
    virtual Layer* globalLayerAt(size_t) { return nullptr; }
    virtual const Layer* globalLayerAt(size_t) const { return nullptr; }

    bool validLayer(Layer::Id id) const;

    virtual void loadScene(SceneContentBuilder& callback, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers) = 0;
    // Re-emit every chunk of one layer into updateHandler (used to repopulate
    // GPU meshes after a layer is re-enabled or its renderer is switched).
    // Only the update side is needed: the GPU slots were freed, so every
    // live chunk must be re-queued for tessellation.
    virtual void reemitLayer(Layer& layer, const Octree::OctreeNodeDataHandler& updateHandler) = 0;
    // Drop tessellation dedup state so a re-emitted layer actually
    // re-tessellates instead of being skipped as up-to-date. Default no-op.
    virtual void invalidateTessellationCache(Layer& layer);

    // ── GPU-resident chunk topology (the only chunk mesh path) ───────────────
    // The host never tessellates: it flattens the octree neighborhood the GPU
    // topology walker needs for one chunk (src/geometry/procedural/OctreeTopologyCompute) and
    // the compute pass writes the chunk's deduped Cartesian vertices and index
    // stream straight into the renderer's packed pools. Scenes without an
    // octree to flatten cannot render geometry.
    enum class ChunkTopologyStatus {
        Ready,      // `out` holds this revision's neighborhood: run the GPU pass
        UpToDate,   // this revision is already on the GPU: skip the chunk
        Unavailable // this scene cannot flatten its nodes: skip the chunk
    };
    // `chunkLod` is the node's stored (1-based) chunk level: the walk target is
    // exactly this value and the published mesh rung is chunkLod - 1. `version`
    // is the node revision the caller captured (commit passes the same value
    // back, so a concurrent brush edit re-emits instead of being swallowed).
    virtual ChunkTopologyStatus buildChunkTopology(Layer& layer, OctreeNodeData& data,
                                                   uint8_t chunkLod, uint32_t version,
                                                   OctreeTopologyInput& out);
    // Records that `version` of this chunk is live on the GPU, so a later walk
    // of the same revision is skipped (UpToDate).
    virtual void commitChunkTopology(Layer& layer, uintptr_t emittingNodeId, uint32_t version);
    // Flattens every octree node whose cube intersects [min, max] into the same
    // node layout the GPU topology pass consumes (entry 0 = world root, corner
    // samples with INFINITY sentinels, children indices). This is the world-SDF
    // query table for consumers that need distances outside the per-chunk
    // topology path (GPU particle/physics collision); it reuses the exact same
    // node representation, so a query interpolates the identical SDF the mesh
    // walker triangulates. Returns false when the layer has no octree.
    // `maxNodes` caps the table; a region that does not fit is reported false.
    virtual bool buildSdfRegionTable(Layer& layer, const glm::vec3& min, const glm::vec3& max,
                                     std::vector<OctreeGpuNode>& out, size_t maxNodes);
    // Flattens every enabled Solid layer's surface octree into the SDF
    // raymarch table consumed by OctreeRaymarchRenderer. Breadth-first so a
    // node-cap hit prunes uniformly (the remaining depth is discarded rather
    // than some regions ending up detailed while others fail). Returns false
    // when the scene has no local octree or no renderable surface node.
    virtual bool buildRaymarchTable(OctreeRaymarchTable& out, size_t maxNodes);
    // Collect SDF debug cubes: the walk emits one callback per node that
    // carries a drawable SDF face, with the node's own cube (band box) so the
    // caller can place a debug cube. Boxes are emitted for nodes at lod==1
    // (the same level the solid ladder uses).
    using SdfCubeCallback = std::function<void(
        const BoundingCube& cube,
        const std::array<float, 8>& sdf,
        uint8_t lod,
        uint version,
        uintptr_t emittingNodeId,
        uint32_t brushIndex
    )>;
    virtual void requestSDFCubes(Layer& layer, OctreeNodeData &data, const SdfCubeCallback& callback, ThreadPool* poolOverride = nullptr);
    // Collect mesh bounding-box debug cubes: walk the octree (subtree rooted at
    // `data`) and emit one callback per surface node whose ladder level equals
    // its chunk LoD (node.lod == node.chunkLod), so the debug overlay shows every
    // node box at the chunk's current resolution instead of a single chunk-sized box.
    using BBoxCallback = std::function<void(const BoundingCube& cube)>;
    virtual void requestBoundingBoxes(Layer& layer, OctreeNodeData &data, const BBoxCallback& callback, ThreadPool* poolOverride = nullptr);
    virtual bool isNodeUpToDate(Layer& layer, OctreeNodeData &data, uint version) = 0;

    // Maximum LoD level a chunk can publish for the given layer (>= 0). The
    // chunk's ladder maxLevel is clamped to this so HeightRootToChunk(N) >= 0
    // always holds — coarse levels never exceed the chunk's own size band.
    virtual int maxChunkLod(const Layer& layer, float minSize) const = 0;

    // Root-lattice origin for the GPU rung gate (must be bit-identical to the
    // tree root min the chunks were tessellated against; per-chunk values
    // mis-align parent cells and cull most rungs).
    virtual glm::vec3 lodRootMin(const Layer& layer) const;
    // Edge length of the layer's octree root cube (0 when there is no tree).
    virtual float lodRootSize(const Layer& layer) const;
private:
    SdfCompressionConfig sdfCompressionConfig_;
    SdfCompressionStats sdfCompressionStats_;
    std::vector<Layer::Id> compressedLayerIds_;
    std::vector<SdfCompressedOctree> compressedLayers_;
    uint64_t sdfCompressionRevision_ = 0;
    uint64_t compressedDocumentRevision_ = 0;
};
