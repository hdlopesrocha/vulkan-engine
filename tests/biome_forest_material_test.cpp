// CPU integration test for BiomeForestBuilder semantic six-slot propagation,
// plan reuse, failure atomicity, activation request dedup and cancellation.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <iostream>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/scenes/BiomeForestAssets.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeMaterialStampPlan.hpp"
#include "src/world/trees/TreeParameters.hpp"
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

class FlatTerrain final : public HeightFunction {
public:
    float getHeightAt(float, float) const override { return 30.0f; }
};

struct NodeBrushSummary {
    bool hasRoot = false;
    std::size_t nodes = 0;
    std::set<int> brushes;
};

void visitNode(Octree& tree, OctreeNode* node, NodeBrushSummary& out) {
    if (!node) return;
    ++out.nodes;
    const int brush = node->getBrush();
    if (brush != DISCARD_BRUSH_INDEX) out.brushes.insert(brush);
    OctreeNode* children[8] = {};
    node->getChildren(*tree.allocator, children);
    for (int i = 0; i < 8; ++i) {
        if (children[i]) visitNode(tree, children[i], out);
    }
}

NodeBrushSummary summarize(Octree& tree) {
    NodeBrushSummary summary;
    if (tree.root) {
        summary.hasRoot = true;
        visitNode(tree, tree.root, summary);
    }
    return summary;
}

bool containsText(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

} // namespace

int main() {
    const FlatTerrain terrain;
    const glm::vec3 center(0.0f);
    const BoundingSphere mapVolume(center, 2048.0f);

    // 1. Default authored canonical forest: semantic plans reach nodes.
    {
        sceneforest::BiomeTreeCache cache;
        std::vector<int> activationRequests;
        cache.setMaterialActivationCallback(
            [&](int brush) { activationRequests.push_back(brush); });

        // Plan dedup transport check with repeated brush slots.
        tree::TreeMaterialStampPlan plan;
        std::string error;
        BotanicalMaterialBinding mixed =
            BotanicalMaterialCatalog::defaultBinding(tree::TreeSpeciesId::CorkOak);
        mixed.branchBark = mixed.trunkBark;
        check(tree::TreeMaterialStampPlan::build(mixed, plan, &error),
              "mixed binding plan for activation dedup: " + error);
        activationRequests.clear();
        cache.requestMaterialActivation(plan);
        check(!activationRequests.empty() &&
                  std::set<int>(activationRequests.begin(),
                                activationRequests.end()).size() ==
                      activationRequests.size(),
              "cache activation transport deduplicates raw procedural brushes per plan");
        for (int brush : activationRequests) {
            check(isProceduralBrush(brush),
                  "cache activation transport forwards only procedural brushes");
        }

        sceneforest::BuildSettings settings =
            sceneforest::makeBuildSettings(foliage::FoliageSettings{});
        settings.useSpeciesProfiles = false;
        settings.treesPerFamily = 6;
        settings.fullDensity = true;
        settings.treeUvScale = glm::vec2(1.0f, 1.0f);
        const BoundingBox bounds(glm::vec3(-2048.0f), glm::vec3(2048.0f));
        auto actualCache = std::make_shared<sceneforest::BiomeTreeCache>();
        std::vector<int> sharedActivation;
        actualCache->setMaterialActivationCallback(
            [&](int brush) { sharedActivation.push_back(brush); });
        std::array<std::unique_ptr<Octree>, sceneforest::kLayerCount>
            sharedTargets;
        std::array<Octree*, sceneforest::kLayerCount> sharedPointers{};
        for (size_t i = 0; i < sharedTargets.size(); ++i) {
            sharedTargets[i] = std::make_unique<Octree>(
                BoundingCube(glm::vec3(-1024.0f), 2048.0f), 512.0f);
            sharedPointers[i] = sharedTargets[i].get();
        }
        const sceneforest::Assets sharedAssets = sceneforest::build(
            terrain, bounds, 64.0f, mapVolume, sharedPointers, actualCache,
            settings, nullptr, "ForestMaterialTest", "test",
            glm::vec3(0.0f), 0.0f);
        check(sharedAssets.instances > 0, "forest placed at least one instance");
        check(!sharedActivation.empty(),
              "forest build publishes semantic activation requests");
        std::size_t stampedLayers = 0;
        bool allExpectedBrushes = true;
        for (size_t index = 0; index < sharedTargets.size(); ++index) {
            const NodeBrushSummary summary = summarize(*sharedTargets[index]);
            if (summary.brushes.empty()) continue;
            ++stampedLayers;
            const std::shared_ptr<const sceneforest::BiomeTreeCache::ModelSet>
                modelSet = actualCache->getOrBuild(
                    settings, nullptr, "ForestMaterialTest");
            if (!modelSet) { allExpectedBrushes = false; continue; }
            const sceneforest::BiomeTreeModel& model = (*modelSet)[index];
            tree::TreeMaterialStampPlan expectedPlan;
            std::string planError;
            if (!tree::TreeMaterialStampPlan::build(
                    model.materials, expectedPlan, &planError)) {
                allExpectedBrushes = false;
                continue;
            }
            for (int brush : summary.brushes) {
                const bool allowed =
                    std::find(expectedPlan.brushes().begin(),
                              expectedPlan.brushes().end(), brush) !=
                    expectedPlan.brushes().end();
                if (!allowed) allExpectedBrushes = false;
            }
        }
        check(stampedLayers == 9, "all nine default forest layers stamped",
              std::to_string(stampedLayers));
        check(allExpectedBrushes,
              "every default forest octree node brush belongs to six-slot plan");
    }

    // 2. Unavailable semantic binding unit fails atomically while successful
    // families continue and no family fallback material is stamped.
    {
        sceneforest::BuildSettings settings =
            sceneforest::makeBuildSettings(foliage::FoliageSettings{});
        settings.useSpeciesProfiles = true;
        settings.familySpecies = {tree::TreeSpeciesId::CorkOak,
                                  tree::TreeSpeciesId::PedunculateOak,
                                  tree::TreeSpeciesId::MaritimePine};
        settings.treesPerFamily = 2;
        settings.fullDensity = true;
        settings.treeUvScale = glm::vec2(1.0f, 1.0f);
        auto cache = std::make_shared<sceneforest::BiomeTreeCache>();
        std::array<std::unique_ptr<Octree>, sceneforest::kLayerCount> targets;
        std::array<Octree*, sceneforest::kLayerCount> targetPointers{};
        for (size_t i = 0; i < targets.size(); ++i) {
            targets[i] = std::make_unique<Octree>(
                BoundingCube(glm::vec3(-1024.0f), 2048.0f), 512.0f);
            targetPointers[i] = targets[i].get();
        }
        const BoundingBox bounds(glm::vec3(-2048.0f), glm::vec3(2048.0f));
        std::ostringstream capturedErr;
        std::streambuf* oldErr = std::cerr.rdbuf(capturedErr.rdbuf());
        const sceneforest::Assets assets = sceneforest::build(
            terrain, bounds, 64.0f, mapVolume, targetPointers, cache,
            settings, nullptr, "ForestMaterialTest", "test",
            glm::vec3(0.0f), 0.0f);
        std::cerr.rdbuf(oldErr);
        check(assets.instances > 0,
              "available forest units still place instances while unavailable family fails");
        bool middleFamilyEmpty = true;
        bool otherFamilyHasNodes = false;
        for (size_t index = 0; index < targets.size(); ++index) {
            const NodeBrushSummary summary = summarize(*targets[index]);
            const bool middle = index / treebiome::kGenerations == 1;
            if (middle && !summary.brushes.empty()) middleFamilyEmpty = false;
            if (!middle && !summary.brushes.empty()) otherFamilyHasNodes = true;
        }
        check(middleFamilyEmpty,
              "unavailable semantic binding leaves family octrees unstamped");
        check(otherFamilyHasNodes,
              "unrelated available forest units still stamp");
        check(!assets.impostors[3] && !assets.foliage[3] &&
                  !assets.impostors[4] && !assets.foliage[4] &&
                  !assets.impostors[5] && !assets.foliage[5],
              "failed unavailable units are not published in final assets");
        const std::string diagnostics = capturedErr.str();
        check(containsText(diagnostics, "semantic material preflight failed") &&
                  containsText(diagnostics, "slot 'trunkBark'") &&
                  containsText(diagnostics, "bark.quercus-robur") &&
                  containsText(diagnostics, "quercus-robur"),
              "forest fail-closed diagnostics identify slot, key and species",
              diagnostics);
    }

    // 3. Cancellation before build performs no stamping.
    {
        auto cache = std::make_shared<sceneforest::BiomeTreeCache>();
        sceneforest::BuildSettings settings =
            sceneforest::makeBuildSettings(foliage::FoliageSettings{});
        settings.treesPerFamily = 1;
        settings.fullDensity = true;
        std::array<std::unique_ptr<Octree>, sceneforest::kLayerCount> targets;
        std::array<Octree*, sceneforest::kLayerCount> targetPointers{};
        for (size_t i = 0; i < targets.size(); ++i) {
            targets[i] = std::make_unique<Octree>(
                BoundingCube(glm::vec3(-1024.0f), 2048.0f), 512.0f);
            targetPointers[i] = targets[i].get();
        }
        std::atomic<bool> cancelled{true};
        const BoundingBox bounds(glm::vec3(-2048.0f), glm::vec3(2048.0f));
        const sceneforest::Assets assets = sceneforest::build(
            terrain, bounds, 64.0f, mapVolume, targetPointers, cache,
            settings, &cancelled, "ForestMaterialTest", "test",
            glm::vec3(0.0f), 0.0f);
        bool anyNodes = false;
        for (auto& who : targets) {
            if (!summarize(*who).brushes.empty()) anyNodes = true;
        }
        check(!anyNodes, "cancelled forest leaves target octrees empty");
        (void)assets;
    }

    std::printf("biome forest material test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
