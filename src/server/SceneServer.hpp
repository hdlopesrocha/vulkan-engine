#pragma once

// Serves a LocalScene's chunk ladder to remote clients over WebServer.
//
// Extracted from src/server/main.cpp so the same wiring serves both a headless scene
// (the standalone `bin/server`) and a live scene owned by the application
// (MyApp's settings toggle). The transport, protocol, snapshot and mesh
// builders stay in their own files (WebServer / ChunkProtocol / ChunkSnapshot /
// ChunkMesh); this class only binds them to one scene:
//
//   * REQUEST_ALL        -> chunksnap::collectAll (thread-safe, takes the tree lock)
//   * scene metadata     -> chunksnap::collectMeta (root lattice + ladder depth)
//   * REQUEST_MESH       -> chunkmesh::buildChunkMesh (one chunk's triangles)
//   * live octree edits  -> pushUpsert / pushDelete, fed by the caller from the
//                           scene's update handlers
//   * agent API          -> optional JSON text handler + /render capture
//                           handler, installed by the owning application
//
// Nothing here depends on how the scene was produced: procedural generation,
// a scene file, or the running application's edited world all stream the same
// way. The class is safe to start/stop repeatedly and callable from any thread.

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "src/server/ChunkIdRegistry.hpp"
#include "src/server/WebServer.hpp"

class LocalScene;
struct OctreeNodeData;

class SceneServer {
public:
    struct Counters {
        uint64_t upserts = 0;
        uint64_t deletes = 0;
    };

    // `scene` must outlive the server (the providers reference it). The scene's
    // tree lock is taken inside the snapshot providers, so live edits are safe.
    SceneServer(LocalScene& scene, uint16_t port = 8080, bool verbose = true);
    ~SceneServer();

    SceneServer(const SceneServer&) = delete;
    SceneServer& operator=(const SceneServer&) = delete;

    // Starts the transport and wires the providers. Throws std::runtime_error
    // when the port cannot be bound.
    void start();
    void stop();
    bool running() const { return running_.load(); }

    // Agent API (install before start()). The text handler receives one JSON
    // command and returns the JSON response; the render handler captures one
    // frame for GET /render. Both run on the transport's client threads, so the
    // host must marshal scene access onto its render thread itself.
    void setTextHandler(WebServer::TextHandler fn) { web_->setTextHandler(std::move(fn)); }
    void setRenderHandler(WebServer::RenderHandler fn) { web_->setRenderHandler(std::move(fn)); }
    void setAnimationTextHandler(WebServer::TextHandler fn) { web_->setAnimationTextHandler(std::move(fn)); }
    void setAnimationVideoHandler(WebServer::AnimationVideoHandler fn) {
        web_->setAnimationVideoHandler(std::move(fn));
    }
    bool hasAgentApi() const { return web_->hasAgentApi(); }
    bool hasAnimationApi() const { return web_->hasAnimationApi(); }
    void broadcastText(const std::string& json) { web_->broadcastText(json); }

    uint16_t port() const { return web_->port(); }
    size_t clientCount() const { return web_->clientCount(); }

    // True when this server is bound to `scene`. MyApp uses it to distinguish
    // an in-place content rebuild (same LocalScene: keep the transport and
    // just reset the chunk-id stream) from a tab switch (different scene:
    // stop/restart the server).
    bool serves(const LocalScene& scene) const { return &scene_ == &scene; }
    // Reset the chunk-id registry and drop queued upserts/deletes before an
    // in-place octree rebuild. The transport and agent API stay connected; the
    // provider guard pauses snapshot walks while the mapping is cleared so a
    // concurrent walk cannot re-register old nodes after the reset.
    void resetStream() {
        if (!running_.load()) return;
        {
            std::unique_lock<std::mutex> lock(providerState_->mutex);
            providerState_->stopped = true;
            providerState_->cv.wait(lock, [&]() { return providerState_->active == 0; });
        }
        ids_.reset();
        web_->clearPendingStream();
        {
            std::lock_guard<std::mutex> lock(providerState_->mutex);
            providerState_->stopped = false;
        }
    }

    // Live octree streaming. `layer` is the scene layer index the node belongs
    // to (0 = opaque terrain, 1 = transparent water by default). Safe from any
    // worker thread; no-ops when the server is not running.
    void pushUpsert(const OctreeNodeData& nd, int layer);
    void pushDelete(const OctreeNodeData& nd, int layer);

    Counters counters() const;

    // Chunk-id registry shared with the providers. Exposed for diagnostics and
    // for callers that want to collect a snapshot themselves (the standalone
    // server prints its chunk counts after loading).
    ChunkIdRegistry& ids() { return ids_; }

private:
    // Keeps the chunk providers safe when the WebServer (and its detached
    // client threads) outlives this SceneServer: a provider that starts after
    // stop() sees `stopped` and returns without touching the scene/registry.
    // stop() waits for in-flight providers before the object is destroyed.
    struct ProviderState {
        std::mutex mutex;
        std::condition_variable cv;
        size_t active = 0;
        bool stopped = false;
    };
    class ProviderGuard {
    public:
        explicit ProviderGuard(const std::shared_ptr<ProviderState>& state);
        ~ProviderGuard();
        ProviderGuard(const ProviderGuard&) = delete;
        ProviderGuard& operator=(const ProviderGuard&) = delete;
        bool ok() const { return ok_; }

    private:
        std::shared_ptr<ProviderState> state_;
        bool ok_ = false;
    };

    LocalScene& scene_;
    std::shared_ptr<WebServer> web_;
    std::shared_ptr<ProviderState> providerState_ = std::make_shared<ProviderState>();
    ChunkIdRegistry ids_;
    std::atomic<bool> running_{false};
    std::atomic<uint64_t> upserts_{0};
    std::atomic<uint64_t> deletes_{0};
    std::atomic<uint64_t> solidUpserts_{0};
    std::atomic<uint64_t> transparentUpserts_{0};
    std::atomic<uint64_t> solidDeletes_{0};
    std::atomic<uint64_t> transparentDeletes_{0};
    bool verbose_ = true;
};
