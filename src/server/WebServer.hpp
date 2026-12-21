#pragma once

// Minimal HTTP + WebSocket server (POSIX sockets, no third-party deps).
//
// Routes:
//   GET / or /index.html  -> serves src/server/web/index.html (the Vue viewer)
//   GET /health           -> {"status":"ok","chunks":N,"clients":N}
//   GET /state            -> agent state JSON (when an agent handler is set)
//   GET /render[?query]   -> one rendered frame as image/png or image/jpeg
//   GET /ws               -> WebSocket upgrade; binary gzipped chunk protocol
//                            plus JSON text frames for the agent control API
//
// Every WebSocket *binary* frame payload is a gzip blob (see ChunkProtocol).
// Client sends gzipped [0x01] to request a full snapshot (or gzipped
// [0x02 + u64 id] to request one chunk's tessellated mesh); the server
// streams live upserts/deletes as the octree changes.
//
// WebSocket *text* frames are UTF-8 JSON commands for the agent API. The
// transport is independent of what the handlers do: the owning app installs a
// text handler (app::AgentController) that marshals camera/layer/brush/scene
// commands onto its render thread and a render handler that captures a Vulkan
// frame on demand.

#include "src/server/AgentRenderRequest.hpp"
#include "src/server/AgentRenderResult.hpp"
#include "src/world/scenes/remote/protocol/ChunkProtocol.hpp"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// The transport is reference-counted (SceneServer owns it through
// std::shared_ptr) because client threads outlive stop(): a scene reload can
// reset the SceneServer while an agent request is still in flight, and the
// detached client thread must not touch a destroyed WebServer.
class WebServer : public std::enable_shared_from_this<WebServer> {
public:
    // JSON command handler (may block; runs on the client thread). Returns the
    // JSON response sent back to the client as a text frame. Must be called
    // through a main-thread queue by the host when it needs scene access.
    using TextHandler = std::function<std::string(const std::string&)>;
    // On-demand frame capture for GET /render (may block; runs on the client
    // thread). Returns false and fills `error` when the host cannot render
    // (e.g. the CPU-only bin/server, or the app is shutting down).
    using RenderHandler = std::function<bool(const AgentRenderRequest&,
                                             AgentRenderResult&,
                                             std::string& error)>;
    // Optional animation-editor video retrieval handler: maps GET
    // /animation/video?query to an already-produced MP4 file on disk. The
    // transport streams it with byte-range support; no video encoding occurs
    // here.
    using AnimationVideoHandler = std::function<bool(const std::string& query,
                                                     std::string& filePath,
                                                     std::string& contentType,
                                                     std::string& error,
                                                     int& status)>;

    explicit WebServer(uint16_t port = 8080);
    ~WebServer();

    WebServer(const WebServer&) = delete;
    WebServer& operator=(const WebServer&) = delete;

    // Non-blocking: spawns accept + flusher threads.
    void start();
    void stop();

    uint16_t port() const { return port_; }

    // Agent API (installed before start()). Handlers are optional: without
    // them /render and WS text frames report a clear "unavailable" error while
    // the binary chunk protocol keeps working.
    void setTextHandler(TextHandler fn) { textHandler_ = std::move(fn); }
    void setRenderHandler(RenderHandler fn) { renderHandler_ = std::move(fn); }
    void setAnimationTextHandler(TextHandler fn) { animationTextHandler_ = std::move(fn); }
    void setAnimationVideoHandler(AnimationVideoHandler fn) { animationVideoHandler_ = std::move(fn); }
    bool hasAgentApi() const { return static_cast<bool>(textHandler_ || renderHandler_); }
    bool hasAnimationApi() const { return static_cast<bool>(animationTextHandler_ || animationVideoHandler_); }
    // Server-pushed JSON event (e.g. scene/layer change notifications). Safe
    // from any thread; broadcast to every connected WS client.
    void broadcastText(const std::string& json);

    // Octree callbacks (thread-safe, callable from any worker thread).
    void pushUpsert(const chunkproto::ChunkRecord& rec);
    void pushDelete(uint64_t id);
    // Drops queued upserts/deletes that belong to a tree that is being rebuilt.
    void clearPendingStream() {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        pendingUpserts_.clear();
        pendingDeletes_.clear();
    }

    // Texture directory served over HTTP:
    //   GET /textures           -> JSON listing (relative path, size, mime)
    //   GET /textures/<rel>     -> the file bytes with a type-appropriate
    //                              Content-Type (png/jpg/tif/dds/ktx2/...)
    // Resolved automatically at start() from the usual texture locations.

    // Snapshot provider for REQUEST_ALL (must be thread-safe).
    void setSnapshotProvider(std::function<std::vector<chunkproto::ChunkRecord>()> fn);

    // Scene-meta provider for REQUEST_ALL (must be thread-safe). Sent once
    // per snapshot right after SNAPSHOT_START.
    void setMetaProvider(std::function<std::vector<chunkproto::SceneMetaLayer>()> fn);

    // Mesh provider for REQUEST_MESH / REQUEST_ALL_MESHES (must be
    // thread-safe). Returns true when the id names a live chunk (mesh may
    // be empty for non-surface chunks).
    void setMeshProvider(std::function<bool(uint64_t, chunkproto::MeshData&)> fn);

    // Reads one texture file under textureRoot_ (containment-checked) and
    // returns its Content-Type. False when missing or outside the root.
    bool loadTextureAsset(const std::string& rel, std::string& out, std::string& contentType);
    // JSON listing of every texture file under textureRoot_.
    std::string listTexturesJson();

    size_t clientCount() const;
    uint64_t upsertsSent() const;
    uint64_t deletesSent() const;
    uint64_t meshesSent() const;

private:
    uint16_t port_;
    int listenFd_ = -1;
    // Shutdown flag. Read from the accept, flusher and client threads while
    // stop() flips it on the caller's thread, so it must be atomic: a plain
    // bool lets the compiler hoist the read out of those loops (the shutdown
    // then never takes effect) and is a data race regardless.
    std::atomic<bool> running_{false};

    void acceptLoop();
    void flusherLoop();
    void clientThread(int fd);
    bool handleHttpOrWs(int fd);
    void wsLoop(int fd);
    void sendSnapshotTo(int fd);
    void sendMeshTo(int fd, uint64_t chunkId);
    // Protocol-compatible handler for REQUEST_ALL_MESHES. The server is
    // SDF-only, so every chunk mesh is empty and the stream is intentionally
    // empty; clients build triangles from the chunk records on the GPU.
    void sendAllMeshesTo(int fd);

    void sendRaw(int fd, const std::vector<uint8_t>& gzipped, uint8_t opcode);
    void sendGzipped(int fd, const std::vector<uint8_t>& raw, uint8_t opcode);
    void broadcastRaw(const std::vector<uint8_t>& gzipped, uint8_t opcode);
    // UTF-8 WebSocket text frame (agent JSON responses/events).
    void sendText(int fd, const std::string& text);
    // Serves GET /state through the agent text handler.
    void sendAgentState(int fd);
    // Serves GET /render through the agent render handler. Query fields:
    //   format=png|jpg, ui=0|1, pos=x,y,z, quat=x,y,z,w, target=x,y,z,
    //   up=x,y,z, fov=<degrees>, width=<px>, height=<px>
    void sendAgentRender(int fd, const std::string& query);
    void sendAnimationVideo(int fd, const std::string& query,
                            const std::map<std::string, std::string>& headers);

    // --- state ---
    mutable std::mutex clientsMutex_;
    std::vector<int> clients_; // active WS fds
    std::mutex sendMutex_;     // serializes whole-frame sends

    std::mutex pendingMutex_;
    std::vector<chunkproto::ChunkRecord> pendingUpserts_;
    std::vector<uint64_t> pendingDeletes_;

    // Serializes whole streams (snapshot START..END vs one flusher flush) so a
    // live broadcast can never interleave inside another client's snapshot.
    // Individual frame writes are still protected by sendMutex_ (lock order:
    // streamMutex_ -> sendMutex_).
    std::mutex streamMutex_;

    std::function<std::vector<chunkproto::ChunkRecord>()> snapshotProvider_;
    std::function<std::vector<chunkproto::SceneMetaLayer>()> metaProvider_;
    std::function<bool(uint64_t, chunkproto::MeshData&)> meshProvider_;
    // Agent API handlers (installed before start(); never mutated after).
    TextHandler textHandler_;
    RenderHandler renderHandler_;
    TextHandler animationTextHandler_;
    AnimationVideoHandler animationVideoHandler_;

    std::thread acceptThread_;
    std::thread flusherThread_;

    std::atomic<uint64_t> upsertsSent_{0};
    std::atomic<uint64_t> deletesSent_{0};
    std::atomic<uint64_t> meshesSent_{0};

    std::string indexHtml_; // cached page
    // Source path + mtime of the cached page: re-read on change so viewer
    // edits are served without a server restart.
    std::string indexPath_;
    std::filesystem::file_time_type indexMtime_{};
    std::mutex indexMutex_;
    std::string loadIndexHtml();
    // Web root serving the built Vue app (the directory holding the resolved
    // index.html, i.e. .../web). loadIndexHtml() sets it as a side effect.
    std::string webRoot_;
    std::string textureRoot_;
    // Serve one static asset from webRoot_ (binary-safe). Returns false for
    // missing files / path escapes; contentType is set from the extension.
    bool loadWebAsset(const std::string& rel, std::string& out, std::string& contentType);
};
