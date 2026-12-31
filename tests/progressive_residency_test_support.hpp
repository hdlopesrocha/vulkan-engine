#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/types/SpaceType.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/residency/ChunkResidencyConfig.hpp"
#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"
#include "src/geometry/octree/residency/ChunkStore.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkResidencyRecord.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"
#include "src/geometry/octree/morton/MortonCode.hpp"

namespace progressive_residency_test_support {

inline constexpr std::uint32_t kLayerId = 0u;

inline std::array<float, 8> makeSurfaceSdf(float salt) {
    std::array<float, 8> sdf{};
    for (int i = 0; i < 8; ++i)
        sdf[static_cast<std::size_t>(i)] =
            ((i & 4) != 0 ? 1.0f : -1.0f) * (1.0f + salt * 0.125f) +
            static_cast<float>(i) * 0.01f;
    return sdf;
}

inline std::array<float, 8> makeNonSurfaceSdf(SpaceType type, float salt) {
    std::array<float, 8> sdf{};
    const float base = type == SpaceType::Solid ? -1.5f : 1.5f;
    for (int i = 0; i < 8; ++i)
        sdf[static_cast<std::size_t>(i)] = base + salt * 0.25f +
                                           static_cast<float>(i) * 0.02f;
    return sdf;
}

inline void setNodePayload(OctreeNode& node, SpaceType type,
                           const std::array<float, 8>& sdf, int salt) {
    float values[8];
    for (std::size_t i = 0; i < 8; ++i) values[i] = sdf[i];
    node.setState(type, values, (salt % 2) == 0,
                  static_cast<std::uint8_t>(1 + salt % 4),
                  static_cast<std::uint8_t>(salt % 3), 2 + salt % 11,
                  glm::vec3(0.1f * static_cast<float>(salt % 5), 0.5f, 0.25f),
                  salt % 7,
                  glm::vec2(1.0f + 0.1f * static_cast<float>(salt % 3),
                            0.5f));
}

inline std::shared_ptr<Octree> makeResidencyTree() {
    auto tree = std::make_shared<Octree>(
        BoundingCube(glm::vec3(0.0f), 16.0f), 8.0f);
    if (!tree || !tree->root || !tree->allocator) return tree;
    setNodePayload(*tree->root, SpaceType::Surface, makeSurfaceSdf(0.0f), 1);
    tree->root->setLod(5);
    tree->root->setChunkLod(2);
    OctreeNode* children[8] = {};
    for (int slot = 0; slot < 8; ++slot) {
        children[slot] = tree->allocator->allocate();
        if (!children[slot]) continue;
        const bool surface = slot == 0 || slot == 1;
        const int salt = 2 + slot;
        if (surface)
            setNodePayload(*children[slot], SpaceType::Surface,
                           makeSurfaceSdf(static_cast<float>(salt)), salt);
        else {
            const SpaceType type = (slot % 2 == 0) ? SpaceType::Solid
                                                   : SpaceType::Empty;
            setNodePayload(*children[slot], type,
                           makeNonSurfaceSdf(type,
                                             static_cast<float>(salt)),
                           salt);
        }
    }
    (void)tree->root->setChildren(*tree->allocator, children);
    // Child slot 0 is a non-leaf surface subtree (chunk 0).
    OctreeNode* grandchildren[8] = {};
    for (int slot = 0; slot < 8; ++slot) {
        grandchildren[slot] = tree->allocator->allocate();
        if (!grandchildren[slot]) continue;
        const bool surface = slot == 0 || slot == 5;
        const int salt = 20 + slot;
        if (surface)
            setNodePayload(*grandchildren[slot], SpaceType::Surface,
                           makeSurfaceSdf(static_cast<float>(salt)), salt);
        else {
            const SpaceType type = (slot % 2 == 0) ? SpaceType::Solid
                                                   : SpaceType::Empty;
            setNodePayload(*grandchildren[slot], type,
                           makeNonSurfaceSdf(type,
                                             static_cast<float>(salt)),
                           salt);
        }
    }
    if (children[0])
        (void)children[0]->setChildren(*tree->allocator, grandchildren);
    return tree;
}

class SimpleGate : public ChunkExternalConsumerGate {
public:
    bool allow = true;
    bool pendingWhenDisallowed = false;
    bool acknowledgeQuiescent(const ChunkKey&, std::uint64_t,
                              std::string* reason) override {
        if (!allow && reason) *reason = "test gate refused";
        return allow;
    }
    ChunkQuiescenceStatus beginPageOut(
        const ChunkQuiescenceRequest& request, std::uint64_t* outTicket,
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal = nullptr) override {
        if (outTicket != nullptr) *outTicket = request.requestId;
        if (allow) return ChunkQuiescenceStatus::Ready;
        if (pendingWhenDisallowed) {
            if (reason) *reason = "test gate pending";
            return ChunkQuiescenceStatus::Pending;
        }
        if (reason) *reason = "test gate refused";
        if (outRefusal != nullptr)
            *outRefusal =
                ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent;
        return ChunkQuiescenceStatus::Refused;
    }
};

class ResidencyFixture {
public:
    std::string rootDir;
    std::string storeDir;
    ChunkStoreManifest manifest;
    std::shared_ptr<ChunkStore> store;
    std::shared_ptr<Octree> tree;
    ChunkResidencyConfig config;
    std::unique_ptr<ChunkResidencyManager> manager;
    SimpleGate gate;
    ChunkKey key0;
    ChunkKey key1;
    WorkIdentity rootIdentity;

    explicit ResidencyFixture(const std::string& name) {
        const char* baseEnv = std::getenv("MORTON_TASK_E_LOG_DIR");
        const std::string base =
            baseEnv != nullptr ? baseEnv
                               : "logs/camera-prioritized-morton/task-e";
        rootDir = base + "/fixture-" + name;
        storeDir = rootDir + "/store";
        std::error_code ec;
        std::filesystem::remove_all(rootDir, ec);
        std::filesystem::create_directories(rootDir, ec);

        ChunkStoreManifest::Spec spec;
        spec.worldId = "progressive-residency-task-e-world";
        spec.worldIdHash = ChunkStoreManifest::hashWorldId(spec.worldId);
        spec.latticeOrigin = glm::vec3(0.0f);
        spec.chunkSize = 8.0f;
        spec.hierarchyPolicy =
            ChunkStoreManifest::HierarchyPolicy::FixedChunkCell;
        spec.rootMin = glm::vec3(0.0f);
        spec.rootLength = 16.0f;
        spec.defaultGzipLevel = 1;
        spec.layers = {{kLayerId, "Terrain", 0u}};
        manifest = ChunkStoreManifest::create(spec);
        std::unique_ptr<ChunkStore> unique;
        (void)ChunkStore::create(storeDir, manifest, unique, nullptr);
        store = std::shared_ptr<ChunkStore>(std::move(unique));

        tree = makeResidencyTree();
        config.enabled = true;
        config.store = store;
        config.pager.saveWorkers = 1;
        config.pager.loadWorkers = 1;
        config.pager.maxQueuedSaveRequests = 8;
        config.pager.maxQueuedLoadRequests = 8;
        config.pager.maxCompletedSaveNotices = 8;
        config.pager.maxCompletedLoadNotices = 8;
        config.pager.maxSaveScratchBytes = 8ull << 20;
        config.pager.maxLoadScratchBytes = 8ull << 20;
        config.pager.codec.maxSnapshotBytes = 1ull << 20;
        config.pager.codec.maxUncompressedBytes = 1ull << 20;
        config.pager.codec.maxStoredBytes = 2ull << 20;
        manager = std::make_unique<ChunkResidencyManager>(store, nullptr,
                                                          config);
        (void)manager->init();
        manager->setExternalConsumerGate(&gate);
        key0 = makeKey(0, 0, 0);
        key1 = makeKey(1, 0, 0);
        rootIdentity = WorkIdentity(MortonCode::root(), kLayerId, 1u);
    }

    ~ResidencyFixture() {
        if (manager) manager->shutdown();
        manager.reset();
        tree.reset();
        store.reset();
        std::error_code ec;
        std::filesystem::remove_all(rootDir, ec);
    }

    ChunkKey makeKey(std::int32_t gx, std::int32_t gy,
                     std::int32_t gz) const {
        ChunkKey key;
        key.worldIdHash = manifest.spec().worldIdHash;
        key.layerId = kLayerId;
        key.gridX = gx;
        key.gridY = gy;
        key.gridZ = gz;
        key.chunkLevel = 0u;
        return key;
    }

    bool registerChunks() {
        return manager->registerChunk(key0, tree).success &&
               manager->registerChunk(key1, tree).success;
    }

    bool saveChunks(int timeoutMs = 5000) {
        std::uint64_t t0 = 0, t1 = 0;
        if (!manager->requestSave(key0, ChunkPriority::High, &t0).success ||
            !manager->requestSave(key1, ChunkPriority::High, &t1).success)
            return false;
        const auto start = std::chrono::steady_clock::now();
        while (std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start)
                   .count() < timeoutMs) {
            (void)manager->processCompletions(16);
            ChunkResidencyRecord r0, r1;
            if (manager->record(key0, r0) && manager->record(key1, r1) &&
                r0.hasPersistedFile && r0.persistedRevision > 0u &&
                r1.hasPersistedFile && r1.persistedRevision > 0u)
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
    }

    bool pageOutKey(const ChunkKey& key, int timeoutMs = 5000) {
        std::uint64_t requestId = 0;
        if (!manager->requestPageOut(key, &requestId).success) return false;
        const auto start = std::chrono::steady_clock::now();
        while (std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start)
                   .count() < timeoutMs) {
            (void)manager->processPageOutRequests(4);
            ChunkResidencyRecord rec;
            if (manager->record(key, rec) &&
                rec.residency == ChunkResidencyState::PagedOut)
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }

    bool waitForPageIn(const ChunkKey& key, int timeoutMs = 5000) {
        const auto start = std::chrono::steady_clock::now();
        while (std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start)
                   .count() < timeoutMs) {
            (void)manager->processCompletions(16);
            ChunkResidencyRecord rec;
            if (manager->record(key, rec) &&
                rec.residency == ChunkResidencyState::Resident)
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
};

}  // namespace progressive_residency_test_support
