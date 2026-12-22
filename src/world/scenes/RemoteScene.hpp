#pragma once

// RemoteScene: a Scene implementation backed by the chunk-streaming server
// instead of local octrees.
//
// MyApp tries this first at startup; when the WebSocket is unreachable it
// falls back to LocalScene (no local state is built in remote mode, so the
// fallback is clean).
//
// Protocol (see src/world/scenes/remote/protocol/ChunkProtocol.hpp): the client only ever learns
// opaque chunk ids, bounding boxes + attributes, and tessellated geometry.
// Chunk ids are session-scoped monotonic numbers minted by the server —
// never node pointers (see src/server/ChunkIdRegistry.hpp). The client's own camera
// never leaves the process.
//
// How it feeds the renderer:
//   - loadScene() ignores the SceneContentBuilder (there is no local octree
//     to build), downloads the snapshot (START/META/BATCH.../END) and replays
//     every chunk record into the given update handlers with a locally-owned
//     stub OctreeNode, then starts the receiver thread for live batches.
//   - The renderer works on stub nodes exactly like octree nodes: NodeID is
//     the stub address, which is stable for the connection lifetime (stubs
//     are never freed until disconnect, so deferred-slot bookkeeping in
//     MyApp/SceneRenderer cannot alias a recycled address).
//   - Chunk geometry is SDF-only on the wire: records carry the cubes + corner
//     samples and the client GPU builds Cartesian vertices. There is no
//     MESH_DATA request in the render path.
//   - requestSDFCubes()/requestBoundingBoxes() synthesize one debug cube per
//     chunk from the record (coarser than the local per-node walk, but the
//     debug overlays consume them unchanged).
//
// Threading: the receiver thread only records into the (thread-safe)
// UniqueChangeCollector lambdas received by loadScene; MyApp dispatches on
// its tessellation threads exactly like the local path.

#include "src/world/scenes/Scene.hpp"
#include "src/core/io/WsClient.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
// Wire codec (src/server/ is compiled into the app too; the protocol is shared).
#include "src/world/scenes/remote/protocol/ChunkProtocol.hpp"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

class RemoteScene : public Scene {
public:
    struct Endpoint {
        std::string host = "127.0.0.1";
        uint16_t port = 8080;
    };

    RemoteScene();
    ~RemoteScene();

    // A remote scene renders locally, so it owns its own light collection too.
    lighting::LightCollection& lights() override { return lights_; }
    const lighting::LightCollection& lights() const override { return lights_; }
    SceneEnvironment& environment() override { return environment_; }
    const SceneEnvironment& environment() const override { return environment_; }

    RemoteScene(const RemoteScene&) = delete;
    RemoteScene& operator=(const RemoteScene&) = delete;

    // TCP + WS handshake only (fast fail). False = keep LocalScene.
    bool connect(const Endpoint& ep, int timeoutMs = 4000);
    bool isConnected() const { return connected_.load(); }
    // Idempotent. Joins the receiver thread.
    void disconnect();
    bool failed() const { return failed_.load(); } // set when socket dies mid-loadScene
    // Scene interface --------------------------------------------------
    lighting::LightCollection lights_;
    SceneEnvironment environment_;
    // Dynamic layers: handlers are indexed by Layer (vector position).
    void loadScene(SceneContentBuilder& callback,
                   std::vector<Octree::OctreeNodeDataHandler> updateHandlers,
                   std::vector<Octree::OctreeNodeDataHandler> deleteHandlers) override;
    void reemitLayer(Layer& layer, const Octree::OctreeNodeDataHandler& updateHandler) override;
    void requestSDFCubes(Layer& layer, OctreeNodeData& data,
                         const SdfCubeCallback& callback,
                         ThreadPool* poolOverride = nullptr) override;
    void requestBoundingBoxes(Layer& layer, OctreeNodeData& data,
                              const BBoxCallback& callback,
                              ThreadPool* poolOverride = nullptr) override;
    bool isNodeUpToDate(Layer& layer, OctreeNodeData& data, uint version) override;
    int maxChunkLod(const Layer& layer, float minSize) const override;
    glm::vec3 lodRootMin(const Layer& layer) const override;

    // ── Dynamic layer list (mirrors the server's layer ids) ──
    // Remote layers carry no local octree: the server owns the trees and only
    // streams chunk records. Layer::id() is the wire id, and the list position
    // matches it (the server's ids are dense 0..N-1).
    size_t layerCount() const override;
    Layer* layerAt(size_t index) override;
    const Layer* layerAt(size_t index) const override;
    Layer* findLayer(Layer::Id id) override;
    const Layer* findLayer(Layer::Id id) const override;
    Layer* addLayer(const std::string& name, LayerRendererType renderer) override;
    bool removeLayer(Layer& layer) override;

private:
    struct Stub {
        OctreeNode node;      // address-stable identity for NodeID use
        BoundingCube cube{glm::vec3(0.0f), 0.0f};
        uint32_t level = 0;
        uint8_t layer = 0;
        bool alive = true;
    };
    void ensureLayerLocked(Layer::Id id);
    void ensureLayerForMetaLocked(uint8_t layer);
    // Grow layers/meta/handlers to cover `layer` (no locks held on entry;
    // acquires in the global order layers -> meta -> handlers).
    void ensureCapacityForLayer(Layer::Id id);

    // Registry ----------------------------------------------------------
    Stub* upsertStub(const chunkproto::ChunkRecord& rec); // creates/refreshes
    Stub* findByNode(OctreeNode* node);                   // stubsMutex held

    // Receiver-thread routing for one gunzipped frame.
    void routeFrame(const std::vector<uint8_t>& raw);
    void receiverLoop();
    void disconnectLocked(); // lifeMutex_ held

    // Connection ----------------------------------------------------------
    WsClient client_;
    // Serializes connect/disconnect (each joins the receiver thread).
    std::mutex lifeMutex_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> failed_{false};
    std::thread receiverThread_;

    // Stored per-layer collector lambdas from loadScene() (index = Layer).
    // Guarded by handlersMutex_ because routeFrame runs on the receiver
    // thread while the main thread may grow the layer list.
    mutable std::mutex handlersMutex_;
    std::vector<Octree::OctreeNodeDataHandler> updateHandlers_;
    std::vector<Octree::OctreeNodeDataHandler> deleteHandlers_;

    // Dynamic layer metadata (names/renderers/enabled). Guarded by layersMutex_.
    mutable std::mutex layersMutex_;
    std::vector<std::shared_ptr<Layer>> layers_;

    // Stub registry (never frees until disconnect).
    mutable std::mutex stubsMutex_;
    std::unordered_map<uint64_t, std::unique_ptr<Stub>> byServer_;
    std::unordered_map<OctreeNode*, uint64_t> byNode_;

    // Scene meta (root lattice + ladder depth per layer, index = Layer).
    mutable std::mutex metaMutex_;
    std::vector<bool> haveMeta_;
    std::vector<glm::vec3> rootMin_;
    std::vector<float> chunkSize_;
    std::vector<uint8_t> rootChunkLod_;

    std::mutex sendMutex_; // serializes frame writes across threads
};
