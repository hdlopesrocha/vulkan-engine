#include "src/server/SceneServer.hpp"

#include <iostream>
#include <stdexcept>

#include "src/server/ChunkMesh.hpp"
#include "src/server/ChunkSnapshot.hpp"
#include "src/geometry/octree/OctreeNodeData.hpp"
#include "src/world/scenes/LocalScene.hpp"

SceneServer::SceneServer(LocalScene& scene, uint16_t port, bool verbose)
    : scene_(scene), web_(std::make_shared<WebServer>(port)), verbose_(verbose) {}

SceneServer::~SceneServer() {
    stop();
}

SceneServer::ProviderGuard::ProviderGuard(const std::shared_ptr<ProviderState>& state)
    : state_(state) {
    std::unique_lock<std::mutex> lock(state_->mutex);
    if (state_->stopped) return;
    ++state_->active;
    ok_ = true;
}

SceneServer::ProviderGuard::~ProviderGuard() {
    if (!ok_) return;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->active > 0) --state_->active;
    }
    state_->cv.notify_all();
}

void SceneServer::start() {
    if (running_.load()) return;
    {
        std::lock_guard<std::mutex> lock(providerState_->mutex);
        providerState_->stopped = false;
    }
    const std::shared_ptr<ProviderState> state = providerState_;
    LocalScene* scenePtr = &scene_;
    ChunkIdRegistry* idsPtr = &ids_;

    // Full chunk listing + scene metadata for REQUEST_ALL. Both take the
    // scene's tree lock internally, so this is safe while the application
    // keeps editing the octree. The guard keeps the raw scene/registry
    // pointers valid for the duration of the call, even if this SceneServer
    // is reset by a scene reload while a client thread is serving a snapshot.
    web_->setSnapshotProvider([state, scenePtr, idsPtr]() {
        ProviderGuard guard(state);
        if (!guard.ok()) return std::vector<chunkproto::ChunkRecord>{};
        return chunksnap::collectAll(*idsPtr, *scenePtr);
    });
    web_->setMetaProvider([state, scenePtr]() {
        ProviderGuard guard(state);
        if (!guard.ok()) return std::vector<chunkproto::SceneMetaLayer>{};
        return chunksnap::collectMeta(*scenePtr);
    });
    // One chunk's tessellated mesh (wireframe overlay / REQUEST_MESH).
    web_->setMeshProvider([state, scenePtr, idsPtr](uint64_t id, chunkproto::MeshData& mesh) {
        ProviderGuard guard(state);
        if (!guard.ok()) return false;
        return chunkmesh::buildChunkMesh(*idsPtr, *scenePtr, id, mesh);
    });

    web_->start();
    running_.store(true);
    if (verbose_) {
        std::cout << "[SceneServer] serving on http://localhost:" << port()
                  << "/ (ws /ws, health /health), layers=" << scene_.layerCount() << std::endl;
        if (web_->hasAgentApi()) {
            std::cout << "[SceneServer] agent API: /state, /render (png/jpg), JSON over ws text frames\n";
        }
    }
}

void SceneServer::stop() {
    if (!running_.exchange(false)) return;
    web_->stop();
    // Wait for a provider that was already walking the tree when stop() was
    // called. After `stopped` is set, any later provider call returns empty
    // without dereferencing the scene/registry pointers.
    {
        std::unique_lock<std::mutex> lock(providerState_->mutex);
        providerState_->stopped = true;
        providerState_->cv.wait(lock, [&]() { return providerState_->active == 0; });
    }
    if (verbose_) {
        const Counters c = counters();
        std::cout << "[SceneServer] stopped (upserts=" << c.upserts << " deletes=" << c.deletes
                  << " clients=" << web_->clientCount() << ")" << std::endl;
    }
}

void SceneServer::pushUpsert(const OctreeNodeData& nd, int layer) {
    if (!running_.load()) return;
    web_->pushUpsert(chunksnap::makeRecord(ids_, nd, static_cast<uint8_t>(layer)));
    upserts_.fetch_add(1);
    if (layer == 0) {
        if ((solidUpserts_.fetch_add(1) + 1) % 2000 == 0 && verbose_) {
            std::cout << "[SceneServer] opaque upserts=" << solidUpserts_.load() << std::endl;
        }
    } else {
        if ((transparentUpserts_.fetch_add(1) + 1) % 2000 == 0 && verbose_) {
            std::cout << "[SceneServer] transparent upserts=" << transparentUpserts_.load() << std::endl;
        }
    }
}

void SceneServer::pushDelete(const OctreeNodeData& nd, int layer) {
    if (!running_.load()) return;
    const uint64_t id = ids_.remove(nd.node);
    if (id == ChunkIdRegistry::kInvalid) return;
    web_->pushDelete(id);
    deletes_.fetch_add(1);
    if (layer == 0) {
        solidDeletes_.fetch_add(1);
    } else {
        transparentDeletes_.fetch_add(1);
    }
}

SceneServer::Counters SceneServer::counters() const {
    Counters c;
    c.upserts = upserts_.load();
    c.deletes = deletes_.load();
    return c;
}
