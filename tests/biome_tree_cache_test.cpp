// CPU contract test for BiomeTreeCache geometry/atlas/material-view artifact
// separation, domain-separated keys, material-only reuse, authored geometry
// fingerprinting, model-set freshness, concurrency/cancellation and memory
// ownership/reclaim.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeGenerationConfig.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/document/FoliageDocument.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& label,
           const std::string& detail = {}) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s%s%s\n", label.c_str(),
                     detail.empty() ? "" : ": ", detail.c_str());
    }
}

tree::TreeParameters smallParams(tree::TreeSpeciesId species, int seed) {
    tree::TreeParameters p = tree::treeSpeciesParameters(
        species, tree::TreeAgeStage::Mature, seed);
    p.maxNodes = std::min(p.maxNodes, 48);
    p.maxIterations = std::min(p.maxIterations, 60);
    p.attractorCount = std::min(p.attractorCount, 48);
    p.foliage.maxClusters = std::min(p.foliage.maxClusters, 12);
    p.meshMinSize = 2.0f;
    return p;
}

bool copyFile(const std::filesystem::path& from,
              const std::filesystem::path& to) {
    std::error_code ec;
    std::filesystem::create_directories(to.parent_path(), ec);
    std::filesystem::copy_file(from, to,
                               std::filesystem::copy_options::overwrite_existing,
                               ec);
    return !ec;
}

class EnvGuard {
public:
    explicit EnvGuard(const char* name) : name_(name) {
        if (const char* value = std::getenv(name)) {
            hadValue_ = true;
            value_ = value;
        }
    }
    ~EnvGuard() { restore(); }
    EnvGuard(const EnvGuard&) = delete;
    EnvGuard& operator=(const EnvGuard&) = delete;

    void set(const std::string& value) {
        setenv(name_, value.c_str(), 1);
    }
    void restore() {
        if (restored_) return;
        restored_ = true;
        if (hadValue_)
            setenv(name_, value_.c_str(), 1);
        else
            unsetenv(name_);
    }

private:
    const char* name_;
    bool hadValue_ = false;
    bool restored_ = false;
    std::string value_;
};

std::filesystem::path makeTempLibraryRoot(const std::string& name) {
    namespace fs = std::filesystem;
    const fs::path root =
        fs::temp_directory_path() / ("biome_tree_cache_test_" + name);
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "assets" / "trees" / "foliage", ec);
    return root;
}

bool copyCanonicalLibrary(const std::filesystem::path& treeDir) {
    namespace fs = std::filesystem;
    const char* canonical[] = {
        "cork-oak-young", "cork-oak-middle-aged", "cork-oak-old",
        "eucalyptus-young", "eucalyptus-mature", "eucalyptus-old",
        "pine-young", "pine-mature", "pine-old"};
    bool ok = true;
    for (const char* type : canonical) {
        const fs::path srcTree =
            fs::path("assets/trees") / (std::string(type) + ".vktree");
        const fs::path dstTree =
            treeDir / (std::string(type) + ".vktree");
        const fs::path srcFoliage =
            fs::path("assets/trees/foliage") /
            (std::string(type) + ".vkfoliage");
        const fs::path dstFoliage =
            treeDir / "foliage" / (std::string(type) + ".vkfoliage");
        if (!copyFile(srcTree, dstTree) || !copyFile(srcFoliage, dstFoliage))
            ok = false;
    }
    return ok;
}

bool bumpTimestamp(const std::filesystem::path& path,
                   std::chrono::microseconds delta) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::file_time_type oldTime = fs::last_write_time(path, ec);
    if (ec) return false;
    fs::last_write_time(path, oldTime + delta, ec);
    if (ec) return false;
    const fs::file_time_type observed = fs::last_write_time(path, ec);
    return !ec && observed != oldTime;
}

bool editTreeDocument(const std::filesystem::path& path,
                      const std::function<void(TreeDocument&)>& mutate,
                      std::string& error) {
    TreeDocument document;
    if (!document.loadFromFile(path.string(), &error)) return false;
    mutate(document);
    if (!document.saveToFile(path.string(), &error)) return false;
    return bumpTimestamp(path, std::chrono::microseconds(1750));
}

bool editFoliageDocument(const std::filesystem::path& path,
                         const std::function<void(FoliageDocument&)>& mutate,
                         std::string& error) {
    FoliageDocument document;
    if (!document.loadFromFile(path.string(), &error)) return false;
    mutate(document);
    if (!document.saveToFile(path.string(), &error)) return false;
    return bumpTimestamp(path, std::chrono::microseconds(2250));
}

} // namespace

int main() {
    namespace fs = std::filesystem;

    // Legacy golden compatibility with Task 24 hashes.
    {
        tree::TreeParameters defaults;
        check(tree::treeGenerationConfig(defaults).hash ==
                  0x9569afef430a3297ull,
              "legacy default treeGenerationConfig golden preserved");
        tree::TreeParameters changed = defaults;
        changed.materials.trunkBark = "bark.quercus-suber";
        check(tree::treeGenerationConfig(changed).hash ==
                  tree::treeGenerationConfig(defaults).hash,
              "legacy hash still ignores semantic binding");
        check(tree::treeGeometryConfig(changed).hash ==
                  tree::treeGeometryConfig(defaults).hash,
              "geometry config ignores semantic binding");
        check(tree::treeMaterialConfig(changed).hash !=
                  tree::treeMaterialConfig(defaults).hash,
              "material config detects semantic binding");
    }

    const sceneforest::BuildSettings settings =
        sceneforest::BuildSettings{};

    // Generated material-only reuse.
    {
        sceneforest::BiomeTreeCache cache;
        tree::TreeParameters pA = smallParams(tree::TreeSpeciesId::CorkOak, 42);
        tree::TreeParameters pB = pA;
        pB.materials.trunkBark = "bark.quercus-ilex";
        pB.materials.branchBark = "bark.quercus-ilex";
        pB.foliage.windResponse = 2.5f;

        auto a = cache.getOrBuildModel(pA, 12.0f, treebiome::Family::Cork,
                                       settings, nullptr, "CacheTest");
        auto b = cache.getOrBuildModel(pB, 12.0f, treebiome::Family::Cork,
                                       settings, nullptr, "CacheTest");
        check(a && b, "generated material views built");
        if (a && b) {
            check(a->geometryKey == b->geometryKey &&
                      a->atlasKey == b->atlasKey,
                  "material-only generated change shares geometry/atlas keys");
            check(a->materialKey != b->materialKey &&
                      a->viewKey != b->viewKey,
                  "material-only generated change has distinct material/view keys");
            check(a->geometry && b->geometry &&
                      a->geometry.get() == b->geometry.get() &&
                      a->tree.get() == b->tree.get(),
                  "material-only generated change reuses geometry artifact");
            check(a->atlasArtifact && b->atlasArtifact &&
                      a->atlasArtifact.get() == b->atlasArtifact.get() &&
                      a->atlas.get() == b->atlas.get(),
                  "material-only generated change reuses atlas artifact");
            check(a->materials == pA.materials && b->materials == pB.materials,
                  "distinct material views retain their own bindings");
            check(a->foliageWindResponse == pA.foliage.windResponse &&
                      b->foliageWindResponse == pB.foliage.windResponse,
                  "material-only windResponse is stored per view");
            check(b->tree->params.materials == pA.materials,
                  "shared geometry handler is not mutated by newer material view");
        }
        auto aAgain = cache.getOrBuildModel(pA, 12.0f, treebiome::Family::Cork,
                                            settings, nullptr, "CacheTest");
        check(aAgain && a && aAgain.get() == a.get(),
              "repeated identical request reuses material view");

        // Atlas key depends on family/tint; geometry still shared.
        auto anotherFamily = cache.getOrBuildModel(
            pA, 12.0f, treebiome::Family::Eucalyptus, settings, nullptr,
            "CacheTest");
        check(anotherFamily && a && anotherFamily->geometry.get() == a->geometry.get() &&
                  anotherFamily->atlasKey != a->atlasKey &&
                  anotherFamily->atlasArtifact.get() !=
                      a->atlasArtifact.get(),
              "different family reuses geometry but invalidates atlas");

        // World height is view-specific without rebuilding geometry/atlas.
        auto taller = cache.getOrBuildModel(pA, 24.0f, treebiome::Family::Cork,
                                            settings, nullptr, "CacheTest");
        check(taller && a && taller->geometry.get() == a->geometry.get() &&
                  taller->atlasArtifact.get() == a->atlasArtifact.get() &&
                  taller->viewKey != a->viewKey && taller->worldHeight == 24.0f,
              "worldHeight is isolated in view key");

        // External refs protect artifacts from reclaim.
        cache.memoryReclaim(UINT64_MAX, false);
        check(a && b && a->geometry && a->atlasArtifact,
              "external view refs keep geometry/atlas alive after reclaim");
        check(cache.memoryCacheBytes() > 0,
              "cache reports nonzero bytes for live artifacts");
    }

    // Reclaim after external refs released clears unpinned artifacts.
    {
        sceneforest::BiomeTreeCache cache;
        tree::TreeParameters p = smallParams(tree::TreeSpeciesId::CorkOak, 7);
        {
            auto m = cache.getOrBuildModel(p, 12.0f, treebiome::Family::Cork,
                                           settings, nullptr, "CacheTest");
            check(m != nullptr, "reclaim fixture view built");
        }
        check(cache.memoryReclaimableBytes() > 0,
              "unreferenced artifacts become reclaimable");
        const auto result = cache.memoryReclaim(UINT64_MAX, false);
        check(result.entriesEvicted == 3 && result.bytesFreed > 0 &&
                  cache.memoryCacheEntries() == 0 &&
                  cache.memoryCacheBytes() == 0,
              "reclaim evicts unstuck view, atlas and geometry once");
    }

    // Cancellation and concurrent single-flight.
    {
        sceneforest::BiomeTreeCache cache;
        tree::TreeParameters p = smallParams(tree::TreeSpeciesId::HolmOak, 9);
        std::atomic<bool> cancelled{true};
        auto none = cache.getOrBuildModel(p, 10.0f, treebiome::Family::Cork,
                                          settings, &cancelled, "CacheTest");
        check(!none && cache.memoryCacheEntries() == 0,
              "cancelled build returns null without caching");
        cancelled.store(false);
        std::atomic<int> ready{0};
        std::vector<std::shared_ptr<const sceneforest::BiomeTreeModel>> out(4);
        std::vector<std::thread> workers;
        for (int i = 0; i < 4; ++i) {
            workers.emplace_back([&, i]() {
                out[static_cast<size_t>(i)] = cache.getOrBuildModel(
                    p, 10.0f, treebiome::Family::Cork, settings, nullptr,
                    "CacheTest");
                ++ready;
            });
        }
        for (auto& worker : workers) worker.join();
        check(ready.load() == 4, "concurrent callers completed");
        bool sameView = out[0] != nullptr;
        for (size_t i = 1; i < out.size(); ++i) {
            sameView = sameView && out[i] && out[i].get() == out[0].get();
        }
        check(sameView, "concurrent identical requests single-flight one view");
        check(cache.memoryCacheEntries() == 3,
              "single-flight concurrent build caches one geometry/atlas/view");
    }

    // Authored material-only reuse, geometry fingerprint and invalid geometry.
    {
        TreeDocument docA;
        std::string error;
        const std::string path = "assets/trees/cork-oak-young.vktree";
        check(docA.loadFromFile(path, &error),
              "authored fixture loads: " + error);
        TreeDocument docB = docA;
        docB.parameters.materials = BotanicalMaterialCatalog::defaultBinding(
            tree::TreeSpeciesId::HolmOak);
        sceneforest::BiomeTreeCache cache;
        auto a = cache.getOrBuildAuthoredModel(
            docA, treebiome::Family::Cork, settings, nullptr, "CacheTest");
        auto b = cache.getOrBuildAuthoredModel(
            docB, treebiome::Family::Cork, settings, nullptr, "CacheTest");
        check(a && b, "authored material views built");
        if (a && b) {
            check(a->geometryKey == b->geometryKey &&
                      a->atlasKey == b->atlasKey,
                  "authored material-only change shares geometry/atlas keys");
            check(a->materialKey != b->materialKey &&
                      a->viewKey != b->viewKey,
                  "authored material-only change has distinct material/view keys");
            check(a->geometry.get() == b->geometry.get() &&
                      a->atlasArtifact.get() == b->atlasArtifact.get(),
                  "authored material-only change shares immutable artifacts");
            check(a->materials == docA.parameters.materials &&
                      b->materials == docB.parameters.materials,
                  "authored views carry current bindings");
        }

        TreeDocument docC = docA;
        check(!docC.nodes.empty(), "authored fixture has skeleton nodes");
        if (!docC.nodes.empty()) {
            docC.nodes[0].position.x += 0.25f;
        }
        TreeDocument docD = docA;
        docD.nodes = docC.nodes; // same counts, different content
        TreeDocument docE = docA;
        docE.nodes = docC.nodes;
        docE.parameters.seed += 1;
        auto c = cache.getOrBuildAuthoredModel(
            docC, treebiome::Family::Cork, settings, nullptr, "CacheTest");
        auto d = cache.getOrBuildAuthoredModel(
            docD, treebiome::Family::Cork, settings, nullptr, "CacheTest");
        auto e = cache.getOrBuildAuthoredModel(
            docE, treebiome::Family::Cork, settings, nullptr, "CacheTest");
        check(c && a && c->geometryKey != a->geometryKey &&
                  c->geometry.get() != a->geometry.get(),
              "authored node content change invalidates geometry despite equal counts");
        check(d && c && d->geometryKey == c->geometryKey &&
                  d->geometry.get() == c->geometry.get(),
              "identical authored geometry fingerprint shared");
        check(e && c && e->geometryKey != c->geometryKey,
              "authored geometry parameter change invalidates geometry key");

        auto otherFamily = cache.getOrBuildAuthoredModel(
            docA, treebiome::Family::Eucalyptus, settings, nullptr,
            "CacheTest");
        check(otherFamily && a &&
                  otherFamily->geometry.get() == a->geometry.get() &&
                  otherFamily->atlasKey != a->atlasKey &&
                  otherFamily->atlasArtifact.get() != a->atlasArtifact.get(),
              "authored family change reuses geometry and rebuilds atlas");

        // Model-set breath: snapshot freshness on a temporary canonical library.
        const fs::path temp = fs::temp_directory_path() / "biome_tree_cache_test_lib";
        std::error_code ec;
        fs::remove_all(temp, ec);
        const fs::path treeDir = temp / "assets/trees";
        const fs::path foliageDir = treeDir / "foliage";
        fs::create_directories(foliageDir, ec);
        const char* canonical[] = {
            "cork-oak-young", "cork-oak-middle-aged", "cork-oak-old",
            "eucalyptus-young", "eucalyptus-mature", "eucalyptus-old",
            "pine-young", "pine-mature", "pine-old"};
        for (const char* type : canonical) {
            const fs::path srcTree = fs::path("assets/trees") / (std::string(type) + ".vktree");
            const fs::path dstTree = treeDir / (std::string(type) + ".vktree");
            const fs::path srcFoliage = fs::path("assets/trees/foliage") /
                                        (std::string(type) + ".vkfoliage");
            const fs::path dstFoliage = foliageDir / (std::string(type) + ".vkfoliage");
            if (!copyFile(srcTree, dstTree) || !copyFile(srcFoliage, dstFoliage)) {
                check(false, "copy authored cache fixture " + std::string(type));
            }
        }
        setenv("VULKAN_TREE_LIBRARY", treeDir.generic_string().c_str(), 1);
        sceneforest::BuildSettings authoredSettings;
        authoredSettings.useSpeciesProfiles = false;
        sceneforest::BiomeTreeCache setCache;
        auto setA = setCache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        check(setA != nullptr, "authored model set builds");
        if (setA) {
            check((*setA)[0].materials == docA.parameters.materials,
                  "model set initial authored binding");
        }
        // Material-only authored library change updates the view set without
        // rebuilding geometry/atlas pointers.
        TreeDocument edited;
        const fs::path editPath = treeDir / "cork-oak-young.vktree";
        check(edited.loadFromFile(editPath.string(), &error),
              "authored edit fixture reloads: " + error);
        edited.parameters.materials =
            BotanicalMaterialCatalog::defaultBinding(tree::TreeSpeciesId::HolmOak);
        check(edited.saveToFile(editPath.string(), &error),
              "authored edit fixture saves: " + error);
        auto setB = setCache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        check(setB != nullptr && setA != nullptr && setB.get() != setA.get(),
              "model set cache refreshes after authored snapshot change");
        if (setA && setB) {
            check((*setB)[0].materials == edited.parameters.materials &&
                      (*setA)[0].materials != (*setB)[0].materials &&
                      (*setB)[0].viewKey != (*setA)[0].viewKey,
                  "refreshed model set carries new authored semantic binding");
            check((*setB)[0].geometry.get() == (*setA)[0].geometry.get() &&
                      (*setB)[0].atlasArtifact.get() ==
                          (*setA)[0].atlasArtifact.get(),
                  "authored material-only model-set refresh reuses geometry/atlas");
            for (size_t i = 1; i < sceneforest::BiomeTreeCache::kLayerCount; ++i) {
                check((*setB)[i].viewKey == (*setA)[i].viewKey &&
                          (*setB)[i].geometry.get() ==
                              (*setA)[i].geometry.get(),
                      "unchanged authored units reuse views/geometry");
            }
        }
        unsetenv("VULKAN_TREE_LIBRARY");
        fs::remove_all(temp, ec);
    }


    // Task 32D focused authored snapshot lifecycle, freshness, invalidation,
    // single-flight, cancellation, race and memory-reclamation tests.
    {
        // 5.1 Initial load and warm reuse: no document parse on warm path.
        EnvGuard env("VULKAN_TREE_LIBRARY");
        const fs::path root = makeTempLibraryRoot("warm");
        const fs::path treeDir = root / "assets" / "trees";
        check(copyCanonicalLibrary(treeDir),
              "warm snapshot fixture library copied");
        env.set(treeDir.generic_string());
        sceneforest::BuildSettings authoredSettings;
        authoredSettings.useSpeciesProfiles = false;

        sceneforest::BiomeTreeCache cache;
        cache.resetAuthoredSnapshotTestState();
        auto setA = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        check(setA != nullptr, "warm fixture cold model set builds");
        check(cache.authoredSnapshotLoadAttemptsForTest() == 1 &&
                  cache.authoredSnapshotPublishCountForTest() == 1,
              "cold authored lookup loads and publishes exactly once");
        auto handleA = cache.authoredSnapshotHandleForTest();
        check(handleA != nullptr, "cold authored lookup publishes snapshot");
        const std::uint64_t scansBefore =
            cache.authoredSnapshotMetadataScansForTest();
        bool warmSameSet = true;
        bool warmSameSnapshot = true;
        for (int i = 0; i < 6; ++i) {
            auto again = cache.getOrBuild(authoredSettings, nullptr,
                                          "CacheTest");
            warmSameSet = warmSameSet && again && setA &&
                          again.get() == setA.get();
            auto handle = cache.authoredSnapshotHandleForTest();
            warmSameSnapshot = warmSameSnapshot && handleA &&
                               handle && handle.get() == handleA.get();
        }
        check(warmSameSet, "warm unchanged calls reuse same model set pointer");
        check(warmSameSnapshot,
              "warm unchanged calls reuse same immutable snapshot handle");
        check(cache.authoredSnapshotLoadAttemptsForTest() == 1 &&
                  cache.authoredSnapshotPublishCountForTest() == 1,
              "warm path performs zero authored document loads");
        check(cache.authoredSnapshotMetadataScansForTest() - scansBefore == 6u,
              "warm path performs one metadata scan per call");
        fs::remove_all(root);
        env.restore();
    }

    {
        // 5.2 Additions, rename, removal, invalid and duplicate failure.
        EnvGuard env("VULKAN_TREE_LIBRARY");
        const fs::path root = makeTempLibraryRoot("lifecycle");
        const fs::path treeDir = root / "assets" / "trees";
        check(copyCanonicalLibrary(treeDir),
              "lifecycle snapshot fixture library copied");
        env.set(treeDir.generic_string());
        sceneforest::BuildSettings authoredSettings;
        authoredSettings.useSpeciesProfiles = false;
        sceneforest::BiomeTreeCache cache;
        cache.resetAuthoredSnapshotTestState();
        auto setA = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        check(setA != nullptr, "lifecycle initial model set builds");
        auto handleA = cache.authoredSnapshotHandleForTest();
        check(handleA != nullptr && cache.authoredSnapshotPublishCountForTest() == 1,
              "lifecycle initial snapshot published");

        TreeDocument extra;
        std::string error;
        check(extra.loadFromFile(
                  (treeDir / "cork-oak-young.vktree").string(), &error),
              "extra authored document fixture loads: " + error);
        extra.treeType = "cache-test-extra";
        extra.layerName = "Cache Test Extra";
        extra.name = "Cache Test Extra";
        const fs::path extraPath = treeDir / "extras" / "extra.vktree";
        check(extra.saveToFile(extraPath.string(), &error),
              "extra authored document saves: " + error);
        auto setAdded = cache.getOrBuild(authoredSettings, nullptr,
                                         "CacheTest");
        auto handleAdded = cache.authoredSnapshotHandleForTest();
        check(setAdded && setAdded.get() == setA.get(),
              "non-canonical added document keeps semantic model set key");
        check(handleAdded && handleAdded.get() != handleA.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 2 &&
                  cache.authoredSnapshotPublishCountForTest() == 2,
              "added authored document refreshes snapshot");

        const fs::path renamedPath = treeDir / "extras" / "renamed.vktree";
        std::error_code ec;
        fs::rename(extraPath, renamedPath, ec);
        check(!ec, "extra authored document renames");
        auto setRenamed = cache.getOrBuild(authoredSettings, nullptr,
                                           "CacheTest");
        auto handleRenamed = cache.authoredSnapshotHandleForTest();
        check(setRenamed && handleRenamed &&
                  handleRenamed.get() != handleAdded.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 3 &&
                  cache.authoredSnapshotPublishCountForTest() == 3,
              "renamed authored document refreshes snapshot");

        fs::remove(renamedPath, ec);
        check(!ec, "extra authored document removes");
        auto setRemoved = cache.getOrBuild(authoredSettings, nullptr,
                                           "CacheTest");
        auto handleRemoved = cache.authoredSnapshotHandleForTest();
        check(setRemoved && handleRemoved &&
                  handleRemoved.get() != handleRenamed.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 4 &&
                  cache.authoredSnapshotPublishCountForTest() == 4,
              "removed authored document refreshes snapshot");

        const fs::path invalidPath = treeDir / "invalid.vktree";
        {
            std::ofstream out(invalidPath, std::ios::binary | std::ios::trunc);
            out << "{ this is not a tree document\n";
        }
        const std::uint64_t publishBeforeInvalid =
            cache.authoredSnapshotPublishCountForTest();
        auto setFallback = cache.getOrBuild(authoredSettings, nullptr,
                                            "CacheTest");
        auto handleAfterInvalid = cache.authoredSnapshotHandleForTest();
        check(setFallback != nullptr &&
                  setFallback.get() != setA.get() &&
                  (*setFallback)[0].geometryKey != (*setA)[0].geometryKey,
              "invalid authored document preserves generated fallback");
        check(handleAfterInvalid &&
                  handleAfterInvalid.get() == handleRemoved.get() &&
                  cache.authoredSnapshotPublishCountForTest() ==
                      publishBeforeInvalid &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 5,
              "failed invalid refresh never publishes partial snapshot");
        fs::remove(invalidPath, ec);
        auto setRecovered = cache.getOrBuild(authoredSettings, nullptr,
                                             "CacheTest");
        auto handleRecovered = cache.authoredSnapshotHandleForTest();
        check(setRecovered != nullptr && handleRecovered &&
                  handleRecovered.get() == handleRemoved.get() &&
                  cache.authoredSnapshotPublishCountForTest() ==
                      publishBeforeInvalid &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 5,
              "restored library reuses retained snapshot without reload");
        if (setRecovered)
            check((*setRecovered)[0].materials ==
                      (*setA)[0].materials,
                  "recovered authored snapshot restores authored bindings");

        const fs::path duplicatePath = treeDir / "duplicate-extra.vktree";
        check(copyFile(treeDir / "cork-oak-young.vktree", duplicatePath),
              "duplicate tree type fixture copied");
        const std::uint64_t publishBeforeDuplicate =
            cache.authoredSnapshotPublishCountForTest();
        auto setDuplicateFallback =
            cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handleAfterDuplicate = cache.authoredSnapshotHandleForTest();
        check(setDuplicateFallback != nullptr &&
                  handleAfterDuplicate &&
                  handleAfterDuplicate.get() == handleRemoved.get() &&
                  cache.authoredSnapshotPublishCountForTest() ==
                      publishBeforeDuplicate &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 6,
              "duplicate tree type fails without publishing snapshot");
        fs::remove(duplicatePath, ec);
        auto setDuplicateRecovered =
            cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handleDuplicateRecovered =
            cache.authoredSnapshotHandleForTest();
        check(setDuplicateRecovered != nullptr &&
                  handleDuplicateRecovered &&
                  handleDuplicateRecovered.get() == handleRemoved.get(),
              "duplicate failure retains previous published snapshot");
        fs::remove_all(root);
        env.restore();
    }

    {
        // 5.3 Authored edits, deterministic metadata signatures and sidecar.
        EnvGuard env("VULKAN_TREE_LIBRARY");
        const fs::path root = makeTempLibraryRoot("edits");
        const fs::path treeDir = root / "assets" / "trees";
        check(copyCanonicalLibrary(treeDir),
              "edit snapshot fixture library copied");
        env.set(treeDir.generic_string());
        sceneforest::BuildSettings authoredSettings;
        authoredSettings.useSpeciesProfiles = false;
        sceneforest::BiomeTreeCache cache;
        cache.resetAuthoredSnapshotTestState();
        auto set0 = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handle0 = cache.authoredSnapshotHandleForTest();
        check(set0 && handle0 && cache.authoredSnapshotLoadAttemptsForTest() == 1,
              "edit fixture cold model set builds");
        const fs::path treePath = treeDir / "cork-oak-young.vktree";
        const fs::path foliagePath =
            treeDir / "foliage" / "cork-oak-young.vkfoliage";
        std::string error;
        std::error_code ec;

        check(editTreeDocument(
                  treePath,
                  [](TreeDocument& document) {
                      document.parameters.materials =
                          BotanicalMaterialCatalog::defaultBinding(
                              tree::TreeSpeciesId::PedunculateOak);
                  },
                  error),
              "material-only authored edit saves: " + error);
        auto set1 = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handle1 = cache.authoredSnapshotHandleForTest();
        check(set1 && handle1 && handle1.get() != handle0.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 2,
              "material-only authored edit refreshes snapshot");
        if (set0 && set1) {
            check((*set1)[0].materials != (*set0)[0].materials &&
                      (*set1)[0].viewKey != (*set0)[0].viewKey &&
                      (*set1)[0].geometry.get() ==
                          (*set0)[0].geometry.get() &&
                      (*set1)[0].atlasArtifact.get() ==
                          (*set0)[0].atlasArtifact.get(),
                  "material-only edit refreshes views and reuses artifacts");
            bool unchangedReused = true;
            for (size_t i = 1; i < sceneforest::BiomeTreeCache::kLayerCount;
                 ++i) {
                unchangedReused =
                    unchangedReused &&
                    (*set1)[i].viewKey == (*set0)[i].viewKey &&
                    (*set1)[i].geometry.get() ==
                        (*set0)[i].geometry.get() &&
                    (*set1)[i].atlasArtifact.get() ==
                        (*set0)[i].atlasArtifact.get();
            }
            check(unchangedReused,
                  "material-only edit keeps unchanged unit artifacts/views");
        }

        check(editTreeDocument(
                  treePath,
                  [](TreeDocument& document) {
                      if (!document.nodes.empty())
                          document.nodes[0].position.x += 0.25f;
                  },
                  error),
              "equal-count node-content authored edit saves: " + error);
        auto set2 = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handle2 = cache.authoredSnapshotHandleForTest();
        check(set2 && set1 && handle2 && handle2.get() != handle1.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 3 &&
                  (*set2)[0].geometryKey != (*set1)[0].geometryKey &&
                  (*set2)[0].geometry.get() != (*set1)[0].geometry.get() &&
                  (*set2)[0].atlasArtifact.get() !=
                      (*set1)[0].atlasArtifact.get(),
              "equal-count authored node edit invalidates geometry/atlas");
        if (set2 && set1) {
            bool unchangedReused = true;
            for (size_t i = 1; i < sceneforest::BiomeTreeCache::kLayerCount;
                 ++i) {
                unchangedReused =
                    unchangedReused &&
                    (*set2)[i].geometry.get() == (*set1)[i].geometry.get() &&
                    (*set2)[i].atlasArtifact.get() ==
                        (*set1)[i].atlasArtifact.get();
            }
            check(unchangedReused,
                  "node edit keeps unchanged unit geometry/atlas pointers");
        }

        check(editTreeDocument(
                  treePath,
                  [](TreeDocument& document) {
                      document.parameters.seed += 1;
                  },
                  error),
              "geometry-parameter authored edit saves: " + error);
        auto set3 = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handle3 = cache.authoredSnapshotHandleForTest();
        check(set3 && set2 && handle3 && handle3.get() != handle2.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 4 &&
                  (*set3)[0].geometryKey != (*set2)[0].geometryKey &&
                  (*set3)[0].geometry.get() != (*set2)[0].geometry.get(),
              "authored geometry parameter edit invalidates geometry");

        const std::uintmax_t oldSize = fs::file_size(treePath);
        const fs::file_time_type oldTime = fs::last_write_time(treePath);
        check(editTreeDocument(
                  treePath,
                  [](TreeDocument& document) {
                      document.description +=
                          " replacement description changes serialized size";
                  },
                  error),
              "size-changing authored replacement saves: " + error);
        fs::last_write_time(treePath, oldTime, ec);
        check(!ec && fs::file_size(treePath) != oldSize &&
                  fs::last_write_time(treePath) == oldTime,
              "size-changing replacement keeps deterministic timestamp");
        auto set4 = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handle4 = cache.authoredSnapshotHandleForTest();
        check(set4 && set3 && handle4 && handle4.get() != handle3.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 5 &&
                  set4.get() == set3.get(),
              "metadata size change refreshes snapshot while semantic key reuses set");

        const fs::file_time_type timestampBefore =
            fs::last_write_time(treePath);
        const std::uintmax_t sizeBefore = fs::file_size(treePath);
        const fs::file_time_type timestampAfter =
            timestampBefore + std::chrono::microseconds(4321);
        fs::last_write_time(treePath, timestampAfter, ec);
        const fs::file_time_type observedTimestamp =
            fs::last_write_time(treePath, ec);
        check(!ec && observedTimestamp != timestampBefore &&
                  fs::file_size(treePath) == sizeBefore,
              "timestamp-only authored replacement is deterministic");
        auto set5 = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handle5 = cache.authoredSnapshotHandleForTest();
        check(set5 && handle5 && handle5.get() != handle4.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 6 &&
                  set5.get() == set4.get(),
              "metadata timestamp change refreshes snapshot while semantic key reuses set");

        FoliageDocument foliageBefore;
        check(foliageBefore.loadFromFile(foliagePath.string(), &error),
              "authored foliage fixture loads: " + error);
        const float editedFoliageSize = foliageBefore.parameters.size + 0.25f;
        check(editFoliageDocument(
                  foliagePath,
                  [editedFoliageSize](FoliageDocument& document) {
                      document.parameters.size = editedFoliageSize;
                  },
                  error),
              "edited foliage sidecar saves: " + error);
        auto set6 = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handle6 = cache.authoredSnapshotHandleForTest();
        check(set6 && set5 && handle6 && handle6.get() != handle5.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 7,
              "modified .vkfoliage sidecar refreshes snapshot");
        if (set6 && set5) {
            check((*set6)[0].geometryKey != (*set5)[0].geometryKey &&
                      (*set6)[0].geometry.get() != (*set5)[0].geometry.get() &&
                      (*set6)[0].tree &&
                      (*set6)[0].tree->params.foliage.size ==
                          editedFoliageSize,
                  "modified foliage sidecar reaches authored geometry build");
            bool unchangedReused = true;
            for (size_t i = 1; i < sceneforest::BiomeTreeCache::kLayerCount;
                 ++i) {
                unchangedReused =
                    unchangedReused &&
                    (*set6)[i].geometry.get() == (*set5)[i].geometry.get() &&
                    (*set6)[i].atlasArtifact.get() ==
                        (*set5)[i].atlasArtifact.get();
            }
            check(unchangedReused,
                  "sidecar edit keeps unchanged unit geometry/atlas pointers");
        }
        fs::remove_all(root);
        env.restore();
    }

    {
        // 5.4 External .vkfoliage dependency outside the authored root.
        EnvGuard env("VULKAN_TREE_LIBRARY");
        const fs::path root = makeTempLibraryRoot("external_sidecar");
        const fs::path treeDir = root / "assets" / "trees";
        check(copyCanonicalLibrary(treeDir),
              "external sidecar fixture library copied");
        std::error_code ec;
        const fs::path externalDir = root / "assets" / "external";
        fs::create_directories(externalDir, ec);
        const fs::path externalFoliage =
            externalDir / "cache-external.vkfoliage";
        const fs::path treePath = treeDir / "cork-oak-young.vktree";
        TreeDocument externalTree;
        std::string error;
        check(externalTree.loadFromFile(treePath.string(), &error),
              "external sidecar tree fixture loads: " + error);
        check(externalTree.foliage.saveToFile(externalFoliage.string(), &error),
              "external foliage sidecar saves: " + error);
        const float externalSize = externalTree.foliage.parameters.size + 0.25f;
        externalTree.foliagePath = "external/cache-external.vkfoliage";
        check(externalTree.saveToFile(treePath.string(), &error),
              "external sidecar tree fixture saves: " + error);
        env.set(treeDir.generic_string());
        sceneforest::BuildSettings authoredSettings;
        authoredSettings.useSpeciesProfiles = false;
        sceneforest::BiomeTreeCache cache;
        cache.resetAuthoredSnapshotTestState();
        auto setA = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handleA = cache.authoredSnapshotHandleForTest();
        check(setA && handleA,
              "external sidecar library cold model set builds");
        check(editFoliageDocument(
                  externalFoliage,
                  [externalSize](FoliageDocument& document) {
                      document.parameters.size = externalSize;
                  },
                  error),
              "external foliage sidecar edit saves: " + error);
        auto setB = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handleB = cache.authoredSnapshotHandleForTest();
        check(setB && setA && handleB && handleB.get() != handleA.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 2 &&
                  (*setB)[0].geometryKey != (*setA)[0].geometryKey &&
                  (*setB)[0].geometry.get() != (*setA)[0].geometry.get() &&
                  (*setB)[0].tree &&
                  (*setB)[0].tree->params.foliage.size == externalSize,
              "external sidecar dependency is included in snapshot freshness");
        fs::remove_all(root);
        env.restore();
    }

    {
        // 5.5 Environment/library path changes cannot reuse another library.
        EnvGuard env("VULKAN_TREE_LIBRARY");
        const fs::path rootA = makeTempLibraryRoot("paths_a");
        const fs::path rootB = makeTempLibraryRoot("paths_b");
        const fs::path treeDirA = rootA / "assets" / "trees";
        const fs::path treeDirB = rootB / "assets" / "trees";
        check(copyCanonicalLibrary(treeDirA) &&
                  copyCanonicalLibrary(treeDirB),
              "path-change fixture libraries copied");
        std::string error;
        check(editTreeDocument(
                  treeDirB / "cork-oak-young.vktree",
                  [](TreeDocument& document) {
                      document.parameters.materials =
                          BotanicalMaterialCatalog::defaultBinding(
                              tree::TreeSpeciesId::PedunculateOak);
                  },
                  error),
              "second library fixture edits material binding: " + error);
        env.set(treeDirA.generic_string());
        sceneforest::BuildSettings authoredSettings;
        authoredSettings.useSpeciesProfiles = false;
        sceneforest::BiomeTreeCache cache;
        cache.resetAuthoredSnapshotTestState();
        auto setA = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handleA = cache.authoredSnapshotHandleForTest();
        check(setA && handleA,
              "first environment library model set builds");
        env.set(treeDirB.generic_string());
        auto setB = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handleB = cache.authoredSnapshotHandleForTest();
        check(setB && setA && handleB && handleA &&
                  handleB.get() != handleA.get() &&
                  setB.get() != setA.get() &&
                  (*setB)[0].materials != (*setA)[0].materials &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 2,
              "second library path refreshes snapshot/model set");
        env.set(treeDirA.generic_string());
        auto setA2 = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto handleA2 = cache.authoredSnapshotHandleForTest();
        check(setA2 && handleA2 && handleB &&
                  handleA2.get() != handleB.get() &&
                  (*setA2)[0].materials == (*setA)[0].materials &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 3,
              "restoring first library path refreshes snapshot again");
        const fs::path missingLibrary = rootA / "does-not-exist";
        env.set(missingLibrary.generic_string());
        const std::uint64_t publishBeforeFailure =
            cache.authoredSnapshotPublishCountForTest();
        auto setFailure = cache.getOrBuild(authoredSettings, nullptr,
                                           "CacheTest");
        auto handleAfterFailure = cache.authoredSnapshotHandleForTest();
        check(setFailure != nullptr && handleAfterFailure &&
                  handleAfterFailure.get() == handleA2.get() &&
                  cache.authoredSnapshotPublishCountForTest() ==
                      publishBeforeFailure,
              "missing library path falls back without replacing previous snapshot");
        fs::remove_all(rootA);
        fs::remove_all(rootB);
        env.restore();
    }

    {
        // 5.6 Explicit invalidation for in-process authored writes and stable
        // snapshot use across key composition/build while invalidation races.
        EnvGuard env("VULKAN_TREE_LIBRARY");
        const fs::path root = makeTempLibraryRoot("invalidation");
        const fs::path treeDir = root / "assets" / "trees";
        check(copyCanonicalLibrary(treeDir),
              "invalidation fixture library copied");
        env.set(treeDir.generic_string());
        sceneforest::BuildSettings authoredSettings;
        authoredSettings.useSpeciesProfiles = false;
        const fs::path treePath = treeDir / "cork-oak-young.vktree";
        std::string error;
        std::error_code ec;

        sceneforest::BiomeTreeCache directCache;
        directCache.resetAuthoredSnapshotTestState();
        auto setA = directCache.getOrBuild(authoredSettings, nullptr,
                                           "CacheTest");
        auto handleA = directCache.authoredSnapshotHandleForTest();
        check(setA && handleA,
              "explicit invalidation fixture cold model set builds");
        const std::uintmax_t oldSize = fs::file_size(treePath);
        const fs::file_time_type oldTime = fs::last_write_time(treePath);
        check(editTreeDocument(
                  treePath,
                  [](TreeDocument& document) {
                      document.parameters.materials =
                          BotanicalMaterialCatalog::defaultBinding(
                              tree::TreeSpeciesId::PedunculateOak);
                  },
                  error),
              "same-size in-process material write saves: " + error);
        fs::last_write_time(treePath, oldTime, ec);
        check(!ec && fs::file_size(treePath) == oldSize &&
                  fs::last_write_time(treePath) == oldTime,
              "explicit invalidation fixture preserves size/timestamp metadata");
        directCache.invalidateAuthoredLibrarySnapshot();
        auto setB = directCache.getOrBuild(authoredSettings, nullptr,
                                           "CacheTest");
        auto handleB = directCache.authoredSnapshotHandleForTest();
        check(setB && setA && handleB && handleB.get() != handleA.get() &&
                  directCache.authoredSnapshotLoadAttemptsForTest() == 2 &&
                  directCache.authoredSnapshotPublishCountForTest() == 2 &&
                  (*setB)[0].materials != (*setA)[0].materials,
              "explicit invalidation reloads changed authored library despite equal metadata");

        const fs::path activeRoot = makeTempLibraryRoot("active_invalidation");
        const fs::path activeTreeDir = activeRoot / "assets" / "trees";
        check(copyCanonicalLibrary(activeTreeDir),
              "active invalidation fixture library copied");
        env.set(activeTreeDir.generic_string());
        const fs::path activeTreePath =
            activeTreeDir / "cork-oak-young.vktree";
        TreeDocument originalActive;
        check(originalActive.loadFromFile(activeTreePath.string(), &error),
              "active invalidation fixture loads: " + error);
        const BotanicalMaterialBinding oldBinding =
            originalActive.parameters.materials;
        sceneforest::BiomeTreeCache activeCache;
        activeCache.resetAuthoredSnapshotTestState();
        std::mutex hookMutex;
        std::condition_variable hookCv;
        bool buildEntered = false;
        bool releaseBuild = false;
        activeCache.setAuthoredSnapshotTestHook(
            [&](const char* phase, const std::string&, int) {
                if (std::string(phase) != "before_model_build") return;
                std::unique_lock<std::mutex> lock(hookMutex);
                buildEntered = true;
                hookCv.notify_all();
                hookCv.wait(lock, [&]() { return releaseBuild; });
            });
        std::shared_ptr<const sceneforest::BiomeTreeCache::ModelSet>
            activeResult;
        std::thread activeWorker([&]() {
            activeResult =
                activeCache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        });
        {
            std::unique_lock<std::mutex> lock(hookMutex);
            hookCv.wait(lock, [&]() { return buildEntered; });
        }
        auto activeHandleBefore =
            activeCache.authoredSnapshotHandleForTest();
        check(activeHandleBefore != nullptr,
              "active builder acquired immutable snapshot");
        check(editTreeDocument(
                  activeTreePath,
                  [](TreeDocument& document) {
                      document.parameters.materials =
                          BotanicalMaterialCatalog::defaultBinding(
                              tree::TreeSpeciesId::PedunculateOak);
                  },
                  error),
              "active invalidation authored write saves: " + error);
        activeCache.invalidateAuthoredLibrarySnapshot();
        auto activeHandleAfterInvalidate =
            activeCache.authoredSnapshotHandleForTest();
        check(activeHandleAfterInvalidate &&
                  activeHandleAfterInvalidate.get() ==
                      activeHandleBefore.get(),
              "invalidation keeps snapshot held by active caller valid");
        {
            std::lock_guard<std::mutex> lock(hookMutex);
            releaseBuild = true;
        }
        hookCv.notify_all();
        activeWorker.join();
        activeCache.setAuthoredSnapshotTestHook({});
        check(activeResult != nullptr && activeHandleBefore &&
                  activeResult->at(0).materials == oldBinding &&
                  activeResult->at(0).materials !=
                      BotanicalMaterialCatalog::defaultBinding(
                          tree::TreeSpeciesId::PedunculateOak),
              "active caller builds fully from its stable old snapshot");
        auto activeHandleAfterBuild =
            activeCache.authoredSnapshotHandleForTest();
        check(activeHandleAfterBuild &&
                  activeHandleAfterBuild.get() == activeHandleBefore.get(),
              "invalidation during active build did not destroy old snapshot");
        auto refreshedSet =
            activeCache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        auto refreshedHandle =
            activeCache.authoredSnapshotHandleForTest();
        check(refreshedSet && refreshedHandle &&
                  refreshedHandle.get() != activeHandleBefore.get() &&
                  (*refreshedSet)[0].materials ==
                      BotanicalMaterialCatalog::defaultBinding(
                          tree::TreeSpeciesId::PedunculateOak) &&
                  activeCache.authoredSnapshotLoadAttemptsForTest() == 2,
              "next lookup after invalidation refreshes and publishes changed snapshot");
        fs::remove_all(root);
        fs::remove_all(activeRoot);
        env.restore();
    }

    {
        // 5.7 Deterministic concurrent single-flight, race retry, and cancel.
        EnvGuard env("VULKAN_TREE_LIBRARY");
        const fs::path root = makeTempLibraryRoot("concurrency");
        const fs::path treeDir = root / "assets" / "trees";
        check(copyCanonicalLibrary(treeDir),
              "concurrency fixture library copied");
        env.set(treeDir.generic_string());
        sceneforest::BuildSettings authoredSettings;
        authoredSettings.useSpeciesProfiles = false;
        std::string error;

        sceneforest::BiomeTreeCache cache;
        cache.resetAuthoredSnapshotTestState();
        constexpr int kCallers = 4;
        std::mutex hookMutex;
        std::condition_variable hookCv;
        int waiters = 0;
        cache.setAuthoredSnapshotTestHook(
            [&](const char* phase, const std::string&, int attempt) {
                const std::string name(phase);
                if (name == "before_load" && attempt == 1) {
                    std::unique_lock<std::mutex> lock(hookMutex);
                    hookCv.wait(lock,
                                [&]() { return waiters >= kCallers - 1; });
                } else if (name == "before_refresh_wait") {
                    std::lock_guard<std::mutex> lock(hookMutex);
                    ++waiters;
                    hookCv.notify_all();
                }
            });
        std::atomic<int> started{0};
        std::atomic<bool> go{false};
        std::vector<std::shared_ptr<const sceneforest::BiomeTreeCache::ModelSet>>
            results(static_cast<size_t>(kCallers));
        std::vector<std::thread> workers;
        for (int i = 0; i < kCallers; ++i) {
            workers.emplace_back([&, i]() {
                ++started;
                while (!go.load(std::memory_order_acquire)) std::this_thread::yield();
                results[static_cast<size_t>(i)] = cache.getOrBuild(
                    authoredSettings, nullptr, "CacheTest");
            });
        }
        while (started.load(std::memory_order_acquire) < kCallers)
            std::this_thread::yield();
        go.store(true, std::memory_order_release);
        for (auto& worker : workers) worker.join();
        cache.setAuthoredSnapshotTestHook({});
        auto sharedHandle = cache.authoredSnapshotHandleForTest();
        bool allValid = sharedHandle != nullptr;
        bool allSame = results[0] != nullptr;
        for (int i = 0; i < kCallers; ++i) {
            const auto& result = results[static_cast<size_t>(i)];
            allValid = allValid && result != nullptr;
            allSame = allSame && result && results[0] &&
                      result.get() == results[0].get();
        }
        check(allValid && allSame,
              "concurrent callers share one snapshot/model-set pointer");
        check(cache.authoredSnapshotLoadAttemptsForTest() == 1 &&
                  cache.authoredSnapshotPublishCountForTest() == 1,
              "concurrent unchanged callers single-flight one authored load");
        check(waiters == kCallers - 1,
              "concurrent callers waited on the in-progress refresh");

        // Controlled file change during in-progress load with waiters.
        const fs::path raceRoot = makeTempLibraryRoot("race");
        const fs::path raceTreeDir = raceRoot / "assets" / "trees";
        check(copyCanonicalLibrary(raceTreeDir),
              "race fixture library copied");
        env.set(raceTreeDir.generic_string());
        sceneforest::BiomeTreeCache raceCache;
        raceCache.resetAuthoredSnapshotTestState();
        std::mutex raceMutex;
        std::condition_variable raceCv;
        int raceWaiters = 0;
        std::atomic<bool> raceEdited{false};
        std::string raceError;
        const fs::path raceTreePath =
            raceTreeDir / "cork-oak-young.vktree";
        raceCache.setAuthoredSnapshotTestHook(
            [&](const char* phase, const std::string&, int attempt) {
                const std::string name(phase);
                if (name == "before_load" && attempt == 1) {
                    std::unique_lock<std::mutex> lock(raceMutex);
                    raceCv.wait(lock,
                                [&]() { return raceWaiters >= kCallers - 1; });
                } else if (name == "before_refresh_wait") {
                    std::lock_guard<std::mutex> lock(raceMutex);
                    ++raceWaiters;
                    raceCv.notify_all();
                } else if (name == "after_load" && attempt == 1 &&
                           !raceEdited.exchange(true)) {
                    raceError.clear();
                    const bool edited = editTreeDocument(
                        raceTreePath,
                        [](TreeDocument& document) {
                            document.parameters.materials =
                                BotanicalMaterialCatalog::defaultBinding(
                                    tree::TreeSpeciesId::PedunculateOak);
                        },
                        raceError);
                    if (!edited) raceError = "race edit failed: " + raceError;
                }
            });
        started.store(0);
        go.store(false);
        std::vector<std::shared_ptr<const sceneforest::BiomeTreeCache::ModelSet>>
            raceResults(static_cast<size_t>(kCallers));
        std::vector<std::thread> raceWorkers;
        for (int i = 0; i < kCallers; ++i) {
            raceWorkers.emplace_back([&, i]() {
                ++started;
                while (!go.load(std::memory_order_acquire)) std::this_thread::yield();
                raceResults[static_cast<size_t>(i)] = raceCache.getOrBuild(
                    authoredSettings, nullptr, "CacheTest");
            });
        }
        while (started.load(std::memory_order_acquire) < kCallers)
            std::this_thread::yield();
        go.store(true, std::memory_order_release);
        for (auto& worker : raceWorkers) worker.join();
        raceCache.setAuthoredSnapshotTestHook({});
        bool raceAllValid = raceCache.authoredSnapshotHandleForTest() != nullptr;
        bool raceAllSame = raceResults[0] != nullptr;
        bool raceAllNewMaterial = raceResults[0] != nullptr;
        for (int i = 0; i < kCallers; ++i) {
            const auto& result = raceResults[static_cast<size_t>(i)];
            raceAllValid = raceAllValid && result != nullptr;
            raceAllSame = raceAllSame && result && raceResults[0] &&
                          result.get() == raceResults[0].get();
            if (result) {
                raceAllNewMaterial =
                    raceAllNewMaterial &&
                    result->at(0).materials ==
                        BotanicalMaterialCatalog::defaultBinding(
                            tree::TreeSpeciesId::PedunculateOak);
            }
        }
        check(raceAllValid && raceAllSame && raceAllNewMaterial &&
                  raceCache.authoredSnapshotLoadAttemptsForTest() == 2 &&
                  raceCache.authoredSnapshotPublishCountForTest() == 1,
              "race during load discards inconsistent candidate, retries and publishes once");
        check(raceWaiters == kCallers - 1,
              "race waiters waited and rechecked freshness after wake-up");

        // Cancellation during refresh retains previously published snapshot.
        const fs::path cancelRoot = makeTempLibraryRoot("cancel");
        const fs::path cancelTreeDir = cancelRoot / "assets" / "trees";
        check(copyCanonicalLibrary(cancelTreeDir),
              "cancel fixture library copied");
        env.set(cancelTreeDir.generic_string());
        sceneforest::BiomeTreeCache cancelCache;
        cancelCache.resetAuthoredSnapshotTestState();
        auto cancelBase = cancelCache.getOrBuild(
            authoredSettings, nullptr, "CacheTest");
        auto cancelHandle = cancelCache.authoredSnapshotHandleForTest();
        check(cancelBase && cancelHandle,
              "cancellation fixture cold snapshot/model set builds");
        const fs::path cancelTreePath =
            cancelTreeDir / "cork-oak-young.vktree";
        check(editTreeDocument(
                  cancelTreePath,
                  [](TreeDocument& document) {
                      document.parameters.materials =
                          BotanicalMaterialCatalog::defaultBinding(
                              tree::TreeSpeciesId::PedunculateOak);
                  },
                  error),
              "cancellation fixture authored edit saves: " + error);
        std::atomic<bool> cancelled{false};
        cancelCache.setAuthoredSnapshotTestHook(
            [&](const char* phase, const std::string&, int) {
                if (std::string(phase) == "after_load")
                    cancelled.store(true, std::memory_order_release);
            });
        auto cancelledRefresh = cancelCache.getOrBuild(
            authoredSettings, &cancelled, "CacheTest");
        cancelCache.setAuthoredSnapshotTestHook({});
        auto handleAfterCancel =
            cancelCache.authoredSnapshotHandleForTest();
        check(cancelledRefresh == nullptr && handleAfterCancel &&
                  handleAfterCancel.get() == cancelHandle.get() &&
                  cancelCache.authoredSnapshotPublishCountForTest() == 1 &&
                  cancelCache.authoredSnapshotLoadAttemptsForTest() == 2,
              "cancelled refresh keeps previous valid snapshot published");
        cancelled.store(false, std::memory_order_release);
        auto cancelRecovered = cancelCache.getOrBuild(
            authoredSettings, nullptr, "CacheTest");
        auto cancelRecoveredHandle =
            cancelCache.authoredSnapshotHandleForTest();
        check(cancelRecovered != nullptr && cancelRecoveredHandle &&
                  cancelRecoveredHandle.get() != cancelHandle.get() &&
                  (*cancelRecovered)[0].materials ==
                      BotanicalMaterialCatalog::defaultBinding(
                          tree::TreeSpeciesId::PedunculateOak) &&
                  cancelCache.authoredSnapshotPublishCountForTest() == 2,
              "lookup after cancelled refresh reloads and publishes");

        // Cancellation during model-set building does not cache partial set.
        sceneforest::BiomeTreeCache buildCancelCache;
        buildCancelCache.resetAuthoredSnapshotTestState();
        std::atomic<bool> buildCancel{false};
        buildCancelCache.setAuthoredSnapshotTestHook(
            [&](const char* phase, const std::string&, int) {
                if (std::string(phase) == "before_model_build")
                    buildCancel.store(true, std::memory_order_release);
            });
        auto cancelledBuild = buildCancelCache.getOrBuild(
            authoredSettings, &buildCancel, "CacheTest");
        buildCancelCache.setAuthoredSnapshotTestHook({});
        auto buildCancelHandle =
            buildCancelCache.authoredSnapshotHandleForTest();
        check(cancelledBuild == nullptr && !buildCancelCache.ready() &&
                  buildCancelHandle != nullptr &&
                  buildCancelCache.authoredSnapshotPublishCountForTest() == 1,
              "cancelled model-set build caches no partial set but keeps snapshot");
        buildCancel.store(false, std::memory_order_release);
        auto buildRecovered = buildCancelCache.getOrBuild(
            authoredSettings, nullptr, "CacheTest");
        check(buildRecovered != nullptr && buildCancelCache.ready() &&
                  buildCancelCache.authoredSnapshotLoadAttemptsForTest() == 1,
              "cancelled model-set build recovers using cached snapshot");
        fs::remove_all(root);
        fs::remove_all(raceRoot);
        fs::remove_all(cancelRoot);
        env.restore();
    }

    {
        // 5.8 Snapshot memory accounting, active-reference pinning and reclaim.
        EnvGuard env("VULKAN_TREE_LIBRARY");
        const fs::path root = makeTempLibraryRoot("reclaim");
        const fs::path treeDir = root / "assets" / "trees";
        check(copyCanonicalLibrary(treeDir),
              "reclaim fixture library copied");
        env.set(treeDir.generic_string());
        sceneforest::BuildSettings authoredSettings;
        authoredSettings.useSpeciesProfiles = false;
        std::string error;
        MemoryBudgetController controller;
        sceneforest::BiomeTreeCache cache;
        cache.setMemoryBudgetController(&controller);
        cache.resetAuthoredSnapshotTestState();
        auto setA = cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        check(setA != nullptr, "reclaim fixture authored model set builds");
        auto initialHandle = cache.authoredSnapshotHandleForTest();
        std::weak_ptr<const void> weakSnapshot = initialHandle;
        check(initialHandle != nullptr,
              "reclaim fixture snapshot published");
        const std::uint64_t bytesWithSnapshot = cache.memoryCacheBytes();
        const std::uint64_t entriesWithSnapshot = cache.memoryCacheEntries();
        check(bytesWithSnapshot > 0 && entriesWithSnapshot > 0,
              "snapshot and artifacts included in cache memory accounting");
        check(controller.accounting().totalAllocated() == bytesWithSnapshot,
              "snapshot bytes tracked in memory budget accounting once");
        const std::uint64_t reclaimableWithHeld =
            cache.memoryReclaimableBytes();
        initialHandle.reset();
        const std::uint64_t reclaimableUnheld =
            cache.memoryReclaimableBytes();
        const std::uint64_t snapshotBytes =
            reclaimableUnheld > reclaimableWithHeld
                ? reclaimableUnheld - reclaimableWithHeld
                : 0u;
        check(snapshotBytes > 1024u,
              "unreferenced snapshot bytes are reclaimable");
        const auto reclaimResult = cache.memoryReclaim(UINT64_MAX, false);
        check(reclaimResult.entriesEvicted > 0 &&
                  reclaimResult.bytesFreed >= snapshotBytes &&
                  weakSnapshot.expired() &&
                  cache.authoredSnapshotHandleForTest() == nullptr,
              "cache reclaim evicts unreferenced snapshot snapshot bytes");
        check(cache.memoryCacheBytes() < bytesWithSnapshot &&
                  cache.memoryCacheEntries() < entriesWithSnapshot,
              "snapshot reclaim lowers cache memory accounting");
        check(setA != nullptr && setA->at(0).tree &&
                  setA->at(0).atlas && setA->at(0).geometry &&
                  setA->at(0).atlasArtifact &&
                  controller.accounting().totalAllocated() ==
                      cache.memoryCacheBytes(),
              "reclaiming snapshot leaves held model views/artifacts valid and accounting consistent");
        auto setAfterReclaim = cache.getOrBuild(
            authoredSettings, nullptr, "CacheTest");
        auto reloadedHandle = cache.authoredSnapshotHandleForTest();
        check(setAfterReclaim != nullptr &&
                  setAfterReclaim.get() == setA.get() &&
                  reloadedHandle != nullptr && reloadedHandle.get() != nullptr &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 2 &&
                  cache.authoredSnapshotPublishCountForTest() == 2,
              "next request reloads snapshot successfully after reclaim");

        // Active builder holds the refreshed snapshot while reclaim runs.
        const fs::path activeTreePath =
            treeDir / "cork-oak-young.vktree";
        check(editTreeDocument(
                  activeTreePath,
                  [](TreeDocument& document) {
                      document.parameters.materials =
                          BotanicalMaterialCatalog::defaultBinding(
                              tree::TreeSpeciesId::PedunculateOak);
                  },
                  error),
              "active reclaim authored edit saves: " + error);
        std::mutex activeMutex;
        std::condition_variable activeCv;
        bool activeEntered = false;
        bool activeRelease = false;
        cache.setAuthoredSnapshotTestHook(
            [&](const char* phase, const std::string&, int) {
                if (std::string(phase) != "before_model_build") return;
                std::unique_lock<std::mutex> lock(activeMutex);
                activeEntered = true;
                activeCv.notify_all();
                activeCv.wait(lock, [&]() { return activeRelease; });
            });
        std::shared_ptr<const sceneforest::BiomeTreeCache::ModelSet>
            activeBuilt;
        std::thread activeBuilder([&]() {
            activeBuilt =
                cache.getOrBuild(authoredSettings, nullptr, "CacheTest");
        });
        {
            std::unique_lock<std::mutex> lock(activeMutex);
            activeCv.wait(lock, [&]() { return activeEntered; });
        }
        auto activeSnapshot = cache.authoredSnapshotHandleForTest();
        check(activeSnapshot != nullptr,
              "active builder acquired refreshed snapshot for reclaim");
        const auto activeReclaim = cache.memoryReclaim(UINT64_MAX, false);
        (void)activeReclaim;
        auto snapshotAfterActiveReclaim =
            cache.authoredSnapshotHandleForTest();
        check(activeSnapshot && snapshotAfterActiveReclaim &&
                  snapshotAfterActiveReclaim.get() == activeSnapshot.get(),
              "active builder snapshot is not evicted by memory reclaim");
        {
            std::lock_guard<std::mutex> lock(activeMutex);
            activeRelease = true;
        }
        activeCv.notify_all();
        activeBuilder.join();
        cache.setAuthoredSnapshotTestHook({});
        auto finalHandle = cache.authoredSnapshotHandleForTest();
        check(activeBuilt != nullptr && activeSnapshot &&
                  finalHandle && finalHandle.get() == activeSnapshot.get() &&
                  cache.authoredSnapshotLoadAttemptsForTest() == 3 &&
                  cache.authoredSnapshotPublishCountForTest() == 3 &&
                  activeBuilt->at(0).materials ==
                      BotanicalMaterialCatalog::defaultBinding(
                          tree::TreeSpeciesId::PedunculateOak),
              "active build completes with stable snapshot after reclaim");
        fs::remove_all(root);
        env.restore();
    }

    std::printf("biome tree cache test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
