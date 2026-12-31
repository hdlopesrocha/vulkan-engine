// CPU contract test for BiomeTreeCache geometry/atlas/material-view artifact
// separation, domain-separated keys, material-only reuse, authored geometry
// fingerprinting, model-set freshness, concurrency/cancellation and memory
// ownership/reclaim.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeGenerationConfig.hpp"
#include "src/world/trees/TreeParameters.hpp"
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

    std::printf("biome tree cache test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
