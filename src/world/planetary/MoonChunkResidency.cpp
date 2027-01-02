#include "src/world/planetary/MoonChunkResidency.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <shared_mutex>
#include <thread>

#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"

namespace {

bool sameManifest(const ChunkStoreManifest& manifest,
                  const ChunkStoreManifest::Spec& spec) {
    return manifest.worldIdHash() == spec.worldIdHash &&
           manifest.worldId() == spec.worldId &&
           manifest.chunkSize() == spec.chunkSize &&
           manifest.hierarchyPolicy() == spec.hierarchyPolicy &&
           manifest.latticeOrigin() == spec.latticeOrigin;
}

} // namespace

MoonChunkResidency::MoonChunkResidency(MoonTerrainOctree& moon,
                                       std::string storeRoot,
                                       const ChunkResidencyConfig& config,
                                       MemoryBudgetController* memoryBudget)
    : moon_(moon),
      storeRoot_(std::move(storeRoot)),
      config_(config),
      gate_(std::make_unique<MoonQuiescenceGate>()),
      memoryBudget_(memoryBudget != nullptr
                        ? memoryBudget
                        : moon_.octree().memoryBudgetController()) {}

MoonChunkResidency::~MoonChunkResidency() { shutdown(); }

ChunkStoreManifest::Spec MoonChunkResidency::makeManifestSpec(
    const MoonTerrainOctree& moon) {
    ChunkStoreManifest::Spec spec;
    spec.worldId = moon.worldId();
    spec.worldIdHash = moon.worldIdHash();
    spec.latticeOrigin = moon.octree().getMin();
    spec.chunkSize = moon.octree().chunkSize;
    spec.hierarchyPolicy = ChunkStoreManifest::HierarchyPolicy::DyadicSubdivision;
    spec.rootMin = moon.octree().getMin();
    spec.rootLength = moon.octree().getLengthX();
    spec.defaultPayloadKind = ChunkPayloadKind::OctreeGzip;
    spec.defaultCodec = ChunkCodecId::Gzip;
    spec.defaultGzipLevel = 1;
    spec.layers = {{0u, "lunar-surface", 0u}};
    return spec;
}

ChunkResult MoonChunkResidency::init(std::string* error) {
    if (initialized_) return ChunkResult::ok();
    if (!moon_.isInitialized()) {
        if (error != nullptr) *error = "Moon octree must be initialized first";
        return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                 "Moon octree must be initialized first");
    }
    const ChunkStoreManifest::Spec spec = makeManifestSpec(moon_);
    std::error_code ec;
    std::filesystem::create_directories(storeRoot_, ec);
    if (ec) {
        const std::string message = "cannot create lunar chunk store directory: " +
                                    ec.message();
        if (error != nullptr) *error = message;
        return ChunkResult::fail(ChunkErrorCode::IoOpenFailed, message);
    }
    const std::string manifestPath =
        (std::filesystem::path(storeRoot_) /
         ChunkStore::kManifestFileName).string();
    std::unique_ptr<ChunkStore> created;
    ChunkResult result;
    if (std::filesystem::exists(manifestPath, ec) && !ec) {
        result = ChunkStore::open(storeRoot_, created);
        if (result.success) {
            const ChunkStoreManifest& existing = created->manifest();
            if (!sameManifest(existing, spec) || !existing.hasLayer(0u)) {
                result = ChunkResult::fail(
                    ChunkErrorCode::ManifestInvalid,
                    "existing lunar chunk store does not match Moon identity");
            }
        }
    } else {
        ChunkStoreManifest manifest = ChunkStoreManifest::create(spec, error);
        if (error != nullptr && !error->empty()) {
            result = ChunkResult::fail(ChunkErrorCode::ManifestInvalid, *error);
        } else {
            result = ChunkStore::create(storeRoot_, manifest, created);
        }
    }
    if (!result.success) {
        if (error != nullptr && error->empty())
            *error = result.error.toString();
        return result;
    }
    store_ = std::shared_ptr<ChunkStore>(std::move(created));
    config_.enabled = true;
    config_.store = store_;
    manager_ = std::make_unique<ChunkResidencyManager>(
        store_, memoryBudget_, config_);
    manager_->setExternalConsumerGate(gate_.get());
    result = manager_->init();
    if (!result.success) {
        if (error != nullptr) *error = result.error.toString();
        manager_.reset();
        store_.reset();
        return result;
    }
    initialized_ = true;
    if (error != nullptr) error->clear();
    return ChunkResult::ok();
}

void MoonChunkResidency::shutdown() {
    if (manager_) manager_->shutdown();
    manager_.reset();
    store_.reset();
    initialized_ = false;
}

const ChunkStoreManifest& MoonChunkResidency::manifest() const {
    return store_->manifest();
}

ChunkStore& MoonChunkResidency::store() { return *store_; }
const ChunkStore& MoonChunkResidency::store() const { return *store_; }
ChunkResidencyManager& MoonChunkResidency::manager() { return *manager_; }
const ChunkResidencyManager& MoonChunkResidency::manager() const {
    return *manager_;
}

ChunkKey MoonChunkResidency::keyForCell(const glm::vec3& cubeMin,
                                        std::uint32_t chunkLevel) const {
    ChunkKey key;
    if (!store_) return key;
    const ChunkStoreManifest& m = store_->manifest();
    const float edge = m.chunkSize() /
                       static_cast<float>(1u << std::min(chunkLevel, 20u));
    const glm::vec3 origin = m.latticeOrigin();
    key.worldIdHash = m.worldIdHash();
    key.layerId = 0u;
    key.chunkLevel = chunkLevel;
    key.gridX = static_cast<std::int32_t>(
        std::llround((cubeMin.x - origin.x) / edge));
    key.gridY = static_cast<std::int32_t>(
        std::llround((cubeMin.y - origin.y) / edge));
    key.gridZ = static_cast<std::int32_t>(
        std::llround((cubeMin.z - origin.z) / edge));
    return key;
}

ChunkKey MoonChunkResidency::keyForChunkAtPoint(
    const glm::vec3& moonLocal, std::uint32_t chunkLevel) const {
    ChunkKey key;
    if (!store_) return key;
    const ChunkStoreManifest& m = store_->manifest();
    const float edge = m.chunkSize() /
                       static_cast<float>(1u << std::min(chunkLevel, 20u));
    const glm::vec3 origin = m.latticeOrigin();
    key.worldIdHash = m.worldIdHash();
    key.layerId = 0u;
    key.chunkLevel = chunkLevel;
    key.gridX = static_cast<std::int32_t>(
        std::floor((moonLocal.x - origin.x) / edge));
    key.gridY = static_cast<std::int32_t>(
        std::floor((moonLocal.y - origin.y) / edge));
    key.gridZ = static_cast<std::int32_t>(
        std::floor((moonLocal.z - origin.z) / edge));
    return key;
}

bool MoonChunkResidency::chunkBounds(const ChunkKey& key, glm::vec3& cubeMin,
                                     float& cubeLength) const {
    if (!store_) return false;
    return store_->boundsForKey(key, cubeMin, cubeLength).success;
}

float MoonChunkResidency::chunkDistanceToCamera(
    const ChunkResidencyRecord& record, const glm::vec3& camera) const {
    const glm::vec3 lo = record.cubeMin;
    const glm::vec3 hi = record.cubeMin +
                         glm::vec3(record.cubeLength);
    const glm::vec3 closest(std::clamp(camera.x, lo.x, hi.x),
                            std::clamp(camera.y, lo.y, hi.y),
                            std::clamp(camera.z, lo.z, hi.z));
    return glm::distance(camera, closest);
}

std::vector<ChunkKey> MoonChunkResidency::discoverSurfaceChunks(
    const glm::vec3& cameraMoonLocal, std::uint32_t chunkLevel,
    std::size_t maxCount) const {
    std::vector<std::pair<float, ChunkKey>> found;
    if (!store_ || maxCount == 0u || chunkLevel > ChunkStoreManifest::kMaxChunkLevel)
        return {};
    const ChunkStoreManifest& m = store_->manifest();
    const float targetEdge = m.chunkSize() /
                             static_cast<float>(1u << chunkLevel);
    const Octree& tree = moon_.octree();
    if (tree.root == nullptr || tree.allocator == nullptr) return {};

    struct Entry {
        OctreeNode* node = nullptr;
        BoundingCube cube{glm::vec3(0.0f), 1.0f};
    };
    std::vector<Entry> stack;
    {
        std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
        stack.push_back({tree.root, BoundingCube(tree.getMin(), tree.getLengthX())});
        while (!stack.empty()) {
            Entry entry = stack.back();
            stack.pop_back();
            if (entry.node == nullptr) continue;
            const float length = entry.cube.getLengthX();
            if (length <= targetEdge * 1.001f) {
                if (length >= targetEdge * 0.999f &&
                    entry.node->getType() == SpaceType::Surface) {
                    const ChunkKey key = keyForCell(entry.cube.getMin(), chunkLevel);
                    const glm::vec3 center = entry.cube.getCenter();
                    found.push_back({glm::distance(cameraMoonLocal, center), key});
                }
                continue;
            }
            if (entry.node->isLeaf()) continue;
            OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                       nullptr, nullptr, nullptr, nullptr};
            entry.node->getChildren(*tree.allocator, children);
            for (int i = 0; i < 8; ++i) {
                if (children[i] != nullptr)
                    stack.push_back({children[i], entry.cube.getChild(i)});
            }
        }
    }
    std::sort(found.begin(), found.end(),
              [](const auto& a, const auto& b) {
                  if (a.first != b.first) return a.first < b.first;
                  return a.second < b.second;
              });
    std::vector<ChunkKey> keys;
    keys.reserve(std::min(maxCount, found.size()));
    for (const auto& item : found) {
        if (keys.size() >= maxCount) break;
        if (std::find(keys.begin(), keys.end(), item.second) == keys.end())
            keys.push_back(item.second);
    }
    return keys;
}

std::vector<ChunkKey> MoonChunkResidency::registerNearbyChunks(
    const glm::vec3& cameraMoonLocal, std::uint32_t chunkLevel,
    std::size_t maxCount, std::size_t* outNewlyRegistered) {
    if (outNewlyRegistered != nullptr) *outNewlyRegistered = 0u;
    std::vector<ChunkKey> ordered;
    if (!initialized_ || maxCount == 0u) return ordered;

    std::vector<std::pair<float, ChunkKey>> candidates;
    auto addCandidate = [&](const ChunkKey& key) {
        for (const auto& existing : candidates)
            if (existing.second == key) return;
        glm::vec3 min(0.0f);
        float length = 0.0f;
        if (!chunkBounds(key, min, length)) return;
        const glm::vec3 center = min + glm::vec3(length * 0.5f);
        candidates.push_back({glm::distance(cameraMoonLocal, center), key});
    };
    const std::vector<ChunkKey> live =
        discoverSurfaceChunks(cameraMoonLocal, chunkLevel,
                              std::max<std::size_t>(maxCount * 4u, 16u));
    for (const ChunkKey& key : live) addCandidate(key);
    // Include persisted chunks around the camera's sub-surface point that are
    // currently paged out (their live nodes were detached).
    const float camLen = glm::length(cameraMoonLocal);
    if (camLen > 1.0e-3f) {
        const glm::vec3 surface = moon_.surfacePointForDirection(
            cameraMoonLocal / camLen);
        const ChunkKey centerKey = keyForChunkAtPoint(surface, chunkLevel);
        glm::vec3 centerMin(0.0f);
        float edge = 0.0f;
        if (chunkBounds(centerKey, centerMin, edge)) {
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dz = -1; dz <= 1; ++dz) {
                        ChunkKey key = centerKey;
                        key.gridX += dx;
                        key.gridY += dy;
                        key.gridZ += dz;
                        glm::vec3 min(0.0f);
                        float length = 0.0f;
                        if (!chunkBounds(key, min, length)) continue;
                        if (!store_->hasChunkFile(key)) continue;
                        addCandidate(key);
                    }
                }
            }
        }
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const auto& a, const auto& b) {
                  if (a.first != b.first) return a.first < b.first;
                  return a.second < b.second;
              });
    for (const auto& item : candidates) {
        if (ordered.size() >= maxCount) break;
        const ChunkKey& key = item.second;
        ChunkResidencyRecord existing;
        if (manager_->record(key, existing)) {
            ordered.push_back(key);
            continue;
        }
        ChunkResult registered =
            manager_->registerChunk(key, moon_.octreeRef());
        if (registered.success) {
            if (outNewlyRegistered != nullptr) ++(*outNewlyRegistered);
            ordered.push_back(key);
        }
    }
    return ordered;
}

ChunkResult MoonChunkResidency::updateCamera(
    const glm::vec3& cameraMoonLocal, float pageInDistanceMeters,
    float pageOutDistanceMeters, std::uint32_t maxPageInPerUpdate,
    std::uint32_t maxPageOutPerUpdate) {
    if (!initialized_) {
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "Moon chunk residency is not initialized");
    }
    std::vector<ChunkResidencyRecord> recs = manager_->records();
    std::vector<std::pair<float, ChunkKey>> pageInCandidates;
    std::vector<std::pair<float, ChunkKey>> pageOutCandidates;
    std::vector<std::pair<float, ChunkKey>> saveCandidates;
    for (const ChunkResidencyRecord& rec : recs) {
        const float distance = chunkDistanceToCamera(rec, cameraMoonLocal);
        manager_->touch(rec.key, distance);
        if (rec.residency == ChunkResidencyState::PagedOut &&
            rec.hasPersistedFile && pageInDistanceMeters > 0.0f &&
            distance <= pageInDistanceMeters) {
            pageInCandidates.push_back({distance, rec.key});
        }
        if (rec.residency == ChunkResidencyState::Resident &&
            pageOutDistanceMeters >= 0.0f &&
            distance >= pageOutDistanceMeters &&
            rec.pinCount == 0u && rec.activeUsers == 0u &&
            rec.readerCount == 0u) {
            if (rec.dirty || rec.durability == ChunkDurabilityState::Dirty) {
                saveCandidates.push_back({distance, rec.key});
            } else if (rec.persistedLosslessExact && rec.hasPersistedFile &&
                       rec.persistedRevision == rec.currentRevision) {
                pageOutCandidates.push_back({distance, rec.key});
            }
        }
    }
    auto nearest = [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first < b.first;
        return a.second < b.second;
    };
    auto farthest = [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first > b.first;
        return a.second < b.second;
    };
    std::sort(pageInCandidates.begin(), pageInCandidates.end(), nearest);
    std::sort(pageOutCandidates.begin(), pageOutCandidates.end(), farthest);
    std::sort(saveCandidates.begin(), saveCandidates.end(), farthest);

    ChunkResult last = ChunkResult::ok();
    for (const auto& item : saveCandidates) {
        if (item.first < pageOutDistanceMeters) break;
        (void)manager_->requestSave(item.second, ChunkPriority::Prefetch);
    }
    std::uint32_t pagedOut = 0u;
    for (const auto& item : pageOutCandidates) {
        if (pagedOut >= maxPageOutPerUpdate) break;
        ChunkResult r = manager_->requestPageOut(item.second);
        if (r.success) ++pagedOut;
        else last = r;
    }
    std::uint32_t pagedIn = 0u;
    for (const auto& item : pageInCandidates) {
        if (pagedIn >= maxPageInPerUpdate) break;
        ChunkResult r = manager_->requestPageIn(item.second,
                                                ChunkPriority::Normal);
        if (r.success) ++pagedIn;
        else last = r;
    }
    (void)poll();
    return last;
}

ChunkResult MoonChunkResidency::requestSave(const ChunkKey& key,
                                            ChunkPriority priority) {
    return manager_->requestSave(key, priority);
}

ChunkResult MoonChunkResidency::requestPageIn(const ChunkKey& key,
                                              ChunkPriority priority,
                                              std::uint64_t* outTicket) {
    return manager_->requestPageIn(key, priority, outTicket);
}

ChunkResult MoonChunkResidency::requestPageOut(const ChunkKey& key,
                                               std::uint64_t* outRequestId) {
    return manager_->requestPageOut(key, outRequestId);
}

ChunkResult MoonChunkResidency::poll() {
    if (!initialized_) {
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "Moon chunk residency is not initialized");
    }
    ChunkResult result = manager_->processPageOutRequests(16);
    if (!result.success) return result;
    return manager_->processCompletions(64);
}

ChunkResult MoonChunkResidency::maintenance() {
    if (!initialized_) {
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "Moon chunk residency is not initialized");
    }
    return manager_->maintenance();
}

bool MoonChunkResidency::saveChunkAndWait(const ChunkKey& key,
                                          int timeoutMs) {
    if (!initialized_) return false;
    const auto start = std::chrono::steady_clock::now();
    bool requested = false;
    while (true) {
        if (!requested) {
            ChunkResidencyRecord rec;
            if (manager_->record(key, rec) &&
                rec.residency == ChunkResidencyState::Resident &&
                rec.persistedRevision >= rec.currentRevision &&
                rec.persistedRevision > 0u && !rec.dirty &&
                !rec.saveInFlight) {
                return true;
            }
            requested = true;
            (void)requestSave(key, ChunkPriority::Normal);
        }
        (void)poll();
        ChunkResidencyRecord rec;
        if (manager_->record(key, rec)) {
            if (rec.persistedRevision >= rec.currentRevision &&
                rec.persistedRevision > 0u && !rec.saveInFlight &&
                rec.durability == ChunkDurabilityState::CleanPersisted)
                return true;
            if (rec.lastSaveError.code != ChunkErrorCode::Ok &&
                !rec.saveInFlight)
                return false;
        }
        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count() >= timeoutMs)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

bool MoonChunkResidency::pageOutChunkAndWait(const ChunkKey& key,
                                             int timeoutMs) {
    if (!initialized_) return false;
    std::uint64_t requestId = 0u;
    ChunkResult started = requestPageOut(key, &requestId);
    if (!started.success) {
        ChunkResidencyRecord rec;
        return manager_->record(key, rec) &&
               rec.residency == ChunkResidencyState::PagedOut;
    }
    const auto start = std::chrono::steady_clock::now();
    while (true) {
        (void)poll();
        ChunkResidencyRecord rec;
        if (manager_->record(key, rec)) {
            if (rec.residency == ChunkResidencyState::PagedOut) return true;
            if (rec.residency == ChunkResidencyState::Resident &&
                rec.pendingPageOutRequestId == 0u &&
                rec.lastPageOutRefusal != ChunkPageOutRefusalReason::None)
                return false;
        }
        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count() >= timeoutMs)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

bool MoonChunkResidency::pageInChunkAndWait(const ChunkKey& key,
                                            int timeoutMs) {
    if (!initialized_) return false;
    ChunkResult started = requestPageIn(key, ChunkPriority::Normal);
    if (!started.success) {
        ChunkResidencyRecord rec;
        return manager_->record(key, rec) &&
               rec.residency == ChunkResidencyState::Resident;
    }
    const auto start = std::chrono::steady_clock::now();
    while (true) {
        (void)poll();
        ChunkResidencyRecord rec;
        if (manager_->record(key, rec)) {
            if (rec.residency == ChunkResidencyState::Resident &&
                !rec.loadInFlight)
                return true;
            if (rec.residency == ChunkResidencyState::Failed) return false;
        }
        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count() >= timeoutMs)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

bool MoonChunkResidency::record(const ChunkKey& key,
                                ChunkResidencyRecord& out) const {
    return manager_ && manager_->record(key, out);
}

std::vector<ChunkResidencyRecord> MoonChunkResidency::records() const {
    return manager_ ? manager_->records() : std::vector<ChunkResidencyRecord>{};
}

ChunkResidencyDiagnostics MoonChunkResidency::diagnostics() const {
    return manager_ ? manager_->diagnostics() : ChunkResidencyDiagnostics{};
}

std::size_t MoonChunkResidency::registeredCount() const {
    return manager_ ? manager_->records().size() : 0u;
}
