#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeTreeAtlasArtifact.hpp"
#include "src/world/scenes/BiomeTreeGeometryArtifact.hpp"
#include "src/world/scenes/BiomeTreeModel.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/core/memory/MemoryReclaimProvider.hpp"

class MemoryBudgetController;
class TreeDocumentLibrary;

namespace tree {
struct TreeParameters;
class TreeMaterialStampPlan;
}
class TreeDocument;

namespace sceneforest {

// App-owned cache of baked tree models with domain-separated immutable
// artifacts:
//   - BiomeTreeGeometryArtifact: generated/authored skeleton/clusters only;
//   - BiomeTreeAtlasArtifact: impostor atlas for geometry/family/seed/tint;
//   - BiomeTreeModel: lightweight material view (binding + presentation).
//
// Semantic material bindings never participate in geometry or atlas keys.
// Material-only changes reuse geometry/atlas pointers while returning a fresh
// immutable material view. Per-key builds are synchronized with condition
// variables; cancellation never leaves an in-flight key cached.
class BiomeTreeCache : public MemoryReclaimProvider {
public:
    static constexpr size_t kLayerCount =
        treebiome::kFamilyCount * treebiome::kGenerations;
    using ModelSet = std::array<BiomeTreeModel, kLayerCount>;

    BiomeTreeCache() = default;
    ~BiomeTreeCache() override;
    BiomeTreeCache(const BiomeTreeCache&) = delete;
    BiomeTreeCache& operator=(const BiomeTreeCache&) = delete;

    void setMemoryBudgetController(MemoryBudgetController* controller);

    const char* memoryReclaimName() const override;
    MemorySubsystem memoryReclaimSubsystem() const override;
    MemoryCategory memoryReclaimCategory() const override {
        return MemoryCategory::ReconstructibleDerived;
    }
    std::uint64_t memoryReclaimableBytes() const override;
    std::uint64_t memoryCacheBytes() const override;
    std::uint64_t memoryCacheEntries() const override;
    MemoryReclaimProvider::Result memoryReclaim(
        std::uint64_t targetBytes, bool urgent) override;

    // Returns the shared model set, building it on first use. The key includes
    // settings plus the actual geometry/material view keys of every canonical
    // unit, including authored library contents, so a material-only authored
    // change refreshes the view set without rebuilding geometry/atlas. `cancel`
    // may be null; returns null if cancelled/failed and retries on later calls.
    std::shared_ptr<const ModelSet> getOrBuild(
        const BuildSettings& settings, std::atomic<bool>* cancel,
        const char* logName);

    // Builds or reuses one immutable material view from generated parameters.
    // Geometry and atlas are cached independently from the material key.
    std::shared_ptr<const BiomeTreeModel> getOrBuildModel(
        const tree::TreeParameters& params, float worldHeight,
        treebiome::Family family, const BuildSettings& settings,
        std::atomic<bool>* cancel, const char* logName);

    // Builds (or reuses) one immutable material view from an authored
    // `.vktree` document. Geometry is fully fingerprinted (skeleton, clusters,
    // roots, features, cavities, details and geometry parameters); binding-only
    // changes share geometry/atlas while returning a distinct material view.
    std::shared_ptr<const BiomeTreeModel> getOrBuildAuthoredModel(
        const TreeDocument& document, treebiome::Family family,
        const BuildSettings& settings, std::atomic<bool>* cancel,
        const char* logName);

    bool ready() const;

    // Explicitly invalidates the cached authored TreeDocumentLibrary
    // freshness state (for known in-process authored-library writes where
    // filesystem metadata may be unreliable). Snapshots still held by active
    // getOrBuild() callers remain valid; the next authored lookup re-evaluates
    // the library and refreshes atomically. Generated species-profile model
    // sets are not invalidated by this call.
    void invalidateAuthoredLibrarySnapshot();

    // App-owned activation transport. Workers call requestMaterialActivation()
    // with an immutable validated plan; the sink (set on the main thread by
    // MyApp) forwards only deduplicated procedural raw brushes to the
    // generator's thread-safe request queue. No Vulkan/generator call occurs
    // from cache or stamp workers.
    void setMaterialActivationCallback(std::function<void(int)> callback);
    void requestMaterialActivation(const tree::TreeMaterialStampPlan& plan);

#ifdef BIOME_TREE_CACHE_TEST_SEAM
    // Narrow CPU-only deterministic instrumentation seam for authored snapshot
    // lifecycle, concurrency barriers, cancellation, race and reclaim tests.
    using AuthoredSnapshotTestHook =
        std::function<void(const char* phase, const std::string& directory,
                           int attempt)>;
    void setAuthoredSnapshotTestHook(AuthoredSnapshotTestHook hook);
    void resetAuthoredSnapshotTestState();
    [[nodiscard]] std::uint64_t authoredSnapshotLoadAttemptsForTest() const;
    [[nodiscard]] std::uint64_t authoredSnapshotMetadataScansForTest() const;
    [[nodiscard]] std::uint64_t authoredSnapshotPublishCountForTest() const;
    [[nodiscard]] std::shared_ptr<const void>
    authoredSnapshotHandleForTest() const;
    // CPU benchmark helpers that expose the exact warm path stages without
    // changing production API or cache semantics.
    [[nodiscard]] std::string authoredSnapshotMetadataSignatureForTest(
        std::string* error = nullptr) const;
    [[nodiscard]] std::shared_ptr<const void>
    acquireAuthoredSnapshotForTest(std::atomic<bool>* cancel,
                                   std::string* error = nullptr);
    [[nodiscard]] std::uint64_t composeModelSetKeyForTest(
        const BuildSettings& settings,
        const std::shared_ptr<const void>& snapshotHandle,
        std::string* error = nullptr) const;
#endif

private:
    struct AuthoredLibrarySnapshot;

    void acquireAuthoredLibrarySnapshot(
        std::atomic<bool>* cancel,
        std::shared_ptr<const AuthoredLibrarySnapshot>& outSnapshot,
        std::string& outError);
    void noteAuthoredMetadataScan() const;
    void notifyAuthoredTestHook(const char* phase,
                                const std::string& directory,
                                int attempt) const;

    std::shared_ptr<const ModelSet> build(
        const BuildSettings& settings,
        const TreeDocumentLibrary* authoredLibrary,
        bool hasAuthoredLibrary,
        const std::string& authoredError,
        std::atomic<bool>* cancel,
        const char* logName);
    std::uint64_t modelSetKey(const BuildSettings& settings) const;

    std::shared_ptr<const BiomeTreeGeometryArtifact> acquireGeometry(
        std::uint64_t geometryKey, std::uint32_t seedBase,
        std::atomic<bool>* cancel, const char* logName,
        const std::function<std::shared_ptr<tree::TreeHandler>()>& builder);
    std::shared_ptr<const BiomeTreeAtlasArtifact> acquireAtlas(
        std::uint64_t atlasKey, std::uint64_t geometryKey,
        std::atomic<bool>* cancel, const char* logName,
        const BiomeTreeGeometryArtifact& geometry,
        treebiome::Family family, const BuildSettings& settings);
    std::shared_ptr<const BiomeTreeModel> acquireView(
        std::uint64_t viewKey, std::shared_ptr<const BiomeTreeGeometryArtifact> geometry,
        std::shared_ptr<const BiomeTreeAtlasArtifact> atlas,
        const BotanicalMaterialBinding& materials,
        std::uint64_t geometryKey, std::uint64_t atlasKey,
        std::uint64_t materialKey, float worldHeight,
        int legacyTrunkMaterial, float foliageWindResponse,
        std::atomic<bool>* cancel, const char* logName);

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::shared_ptr<const ModelSet> models_;
    std::uint64_t modelsKey_ = 0;
    std::uint64_t modelsSnapshotRevision_ = 0;
    bool hasModelsKey_ = false;
    bool hasModelsSnapshotRevision_ = false;
    bool building_ = false;

    std::unordered_map<std::uint64_t,
                       std::shared_ptr<const BiomeTreeGeometryArtifact>>
        geometryCache_;
    std::unordered_map<std::uint64_t,
                       std::shared_ptr<const BiomeTreeAtlasArtifact>>
        atlasCache_;
    std::unordered_map<std::uint64_t,
                       std::shared_ptr<const BiomeTreeModel>>
        modelCache_;
    std::unordered_set<std::uint64_t> buildingGeometry_;
    std::unordered_set<std::uint64_t> buildingAtlases_;
    std::unordered_set<std::uint64_t> buildingModels_;
    std::unordered_map<std::uint64_t, std::uint64_t> geometryLastUse_;
    std::unordered_map<std::uint64_t, std::uint64_t> atlasLastUse_;
    std::unordered_map<std::uint64_t, std::uint64_t> modelLastUse_;
    MemoryBudgetController* memoryBudgetController_ = nullptr;
    std::uint64_t useTick_ = 0;
    mutable std::mutex activationMutex_;
    std::function<void(int)> materialActivationCallback_;

    // Authored-library snapshot state is synchronized independently from
    // mutex_ so filesystem metadata scans and document parsing never hold the
    // artifact/model-set lock. Lock order when both are needed is mutex_ then
    // authoredMutex_ (getOrBuild acquires/releases authoredMutex_ before
    // entering the model-set loop).
    mutable std::mutex authoredMutex_;
    std::condition_variable authoredCv_;
    std::shared_ptr<const AuthoredLibrarySnapshot> authoredSnapshot_;
    std::uint64_t authoredInvalidationSerial_ = 0u;
    std::uint64_t authoredRevisionCounter_ = 0u;
    bool authoredRefreshing_ = false;
    std::uint64_t authoredLastUse_ = 0u;
    // Inert unless compiled with BIOME_TREE_CACHE_TEST_SEAM. Declared
    // unconditionally so test and production translation units share the same
    // class layout when the runtime object cache is reused across suites.
    using AuthoredSnapshotTestHookFn =
        std::function<void(const char*, const std::string&, int)>;
    AuthoredSnapshotTestHookFn authoredTestHook_;
    mutable std::uint64_t authoredLoadAttempts_ = 0u;
    mutable std::uint64_t authoredMetadataScans_ = 0u;
    mutable std::uint64_t authoredPublishCount_ = 0u;

    std::shared_ptr<const BiomeTreeGeometryArtifact> trackGeometry(
        std::shared_ptr<BiomeTreeGeometryArtifact> artifact);
    std::shared_ptr<const BiomeTreeAtlasArtifact> trackAtlas(
        std::shared_ptr<BiomeTreeAtlasArtifact> artifact);
    std::shared_ptr<const BiomeTreeModel> trackModel(
        std::shared_ptr<BiomeTreeModel> model);
    std::shared_ptr<const AuthoredLibrarySnapshot> trackSnapshot(
        std::shared_ptr<AuthoredLibrarySnapshot> snapshot);
    static std::uint64_t estimateGeometryBytes(
        const BiomeTreeGeometryArtifact& geometry);
    static std::uint64_t estimateAtlasBytes(
        const BiomeTreeAtlasArtifact& atlas);
    static std::uint64_t estimateViewBytes(const BiomeTreeModel& model);
};

} // namespace sceneforest
