// End-to-end CPU integration test for semantic tree material runtime flow:
// TreeDocument v3 -> BiomeTreeCache material view -> TreeMaterialStampPlan ->
// semantic TreeHandler stamp -> octree node brushes -> OctreeRaymarchTable
// active brush indices -> ProceduralMaterialActivation lifecycle/pins.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/render/gpu/resources/procedural/ProceduralMaterialActivation.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeMaterialStampPlan.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/document/TreeDocument.hpp"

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

void visitNode(Octree& tree, OctreeNode* node, std::set<int>& brushes) {
    if (!node) return;
    if (node->getBrush() != DISCARD_BRUSH_INDEX)
        brushes.insert(node->getBrush());
    OctreeNode* children[8] = {};
    node->getChildren(*tree.allocator, children);
    for (int i = 0; i < 8; ++i) {
        if (children[i]) visitNode(tree, children[i], brushes);
    }
}

std::set<int> nodeBrushes(Octree& tree) {
    std::set<int> out;
    if (tree.root) visitNode(tree, tree.root, out);
    return out;
}

} // namespace

int main() {
    sceneforest::BuildSettings settings =
        sceneforest::makeBuildSettings(foliage::FoliageSettings{});
    settings.treeUvScale = glm::vec2(1.0f, 1.0f);

    // 1. TreeDocument v3 -> cache view -> plan -> octree -> active brush table.
    TreeDocument docA;
    std::string error;
    check(docA.loadFromFile("assets/trees/cork-oak-young.vktree", &error),
          "integration authored document loads: " + error);
    auto cache = std::make_shared<sceneforest::BiomeTreeCache>();
    std::vector<int> activationSink;
    cache->setMaterialActivationCallback(
        [&](int brush) { activationSink.push_back(brush); });
    auto viewA = cache->getOrBuildAuthoredModel(
        docA, treebiome::Family::Cork, settings, nullptr,
        "RuntimeIntegration");
    check(viewA && viewA->tree && viewA->atlas,
          "authored model view resolves");
    check(viewA && viewA->materials == docA.parameters.materials,
          "view carries exact TreeDocument six-slot binding");
    tree::TreeMaterialStampPlan planA;
    check(viewA && tree::TreeMaterialStampPlan::build(
                        viewA->materials, planA, &error),
          "view binding builds reusable stamp plan: " + error);
    activationSink.clear();
    cache->requestMaterialActivation(planA);
    check(!activationSink.empty(),
          "cache forwards semantic procedural brush activation request");
    std::set<int> expectedPlanBrushes;
    for (int brush : planA.brushes())
        if (isValidBrush(brush)) expectedPlanBrushes.insert(brush);

    Octree octree(BoundingCube(glm::vec3(-64.0f), 128.0f), 512.0f);
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    const Transformation model(glm::vec3(8.0f), glm::vec3(0.0f), 0.0f, 0.0f,
                               0.0f);
    error.clear();
    check(viewA && viewA->tree->applyToOctree(
                        octree, noop, noop, model, planA,
                        Simplifier(0.05f), settings.treeUvScale, &error),
          "semantic plan stamp succeeds: " + error);
    const std::set<int> stampedBrushes = nodeBrushes(octree);
    check(!stampedBrushes.empty(), "semantic stamp wrote node brushes");
    bool subset = true;
    for (int brush : stampedBrushes) {
        if (!expectedPlanBrushes.count(brush)) subset = false;
    }
    check(subset, "all stamped node brushes belong to six-slot plan");

    // OctreeRaymarchTable active brush index derivation from stamped nodes.
    OctreeRaymarchTable table;
    table.clear();
    table.layerRoots.push_back({});
    std::vector<uint32_t> layerBases;
    std::vector<int32_t> layerRaw;
    for (int brush : stampedBrushes) {
        layerRaw.push_back(static_cast<int32_t>(brush));
        if (isProceduralBrush(brush))
            layerBases.push_back(static_cast<uint32_t>(brushBaseIndex(brush)));
    }
    std::sort(layerBases.begin(), layerBases.end());
    layerBases.erase(std::unique(layerBases.begin(), layerBases.end()),
                     layerBases.end());
    table.layerProceduralBrushes.push_back(layerBases);
    table.layerBrushIndices.push_back(layerRaw);
    table.rebuildActiveProceduralBrushes();
    check(static_cast<int>(table.activeBrushIndices.size()) ==
              static_cast<int>(stampedBrushes.size()),
          "raymarch table active indices cover stamped node brushes",
          "active=" + std::to_string(table.activeBrushIndices.size()) +
              " stamps=" + std::to_string(stampedBrushes.size()) +
              " raw=" + std::to_string(layerRaw.size()));

    // 2. Semantic activation queue/pin lifecycle driven by plan brushes.
    ProceduralMaterialActivation activation(8);
    activation.beginGeneration(100);
    for (int brush : planA.brushes()) {
        if (isProceduralBrush(brush))
            check(activation.requestBrush(100, brush),
                  "plan procedural brush request accepted for generation");
    }
    std::vector<int> requested;
    check(activation.takeRequests(100, requested, &error) && !requested.empty(),
          "activation queue returns deterministic requests: " + error);
    check(std::is_sorted(requested.begin(), requested.end()) &&
              std::adjacent_find(requested.begin(), requested.end()) ==
                  requested.end(),
          "activation queue request list sorted/deduplicated");
    std::set<uint32_t> planBases;
    for (const auto& resolution : planA.resolutions()) {
        if (resolution.available() && resolution.domain.procedural()) {
            const uint32_t base = static_cast<uint32_t>(
                resolution.domain.procedural()->index());
            planBases.insert(base);
            check(activation.pinBase(base, 100, &error),
                  "plan procedural base pinned: " + error);
            check(activation.assignBase(base) >= 0,
                  "plan procedural base assigned logical slot");
        }
    }
    check(activation.pinnedBaseCount() == planBases.size(),
          "all available procedural bases pinned for generation");
    check(!activation.requestBrush(99, makeProceduralBrush(30)),
          "obsolete generation request rejected");
    activation.beginGeneration(101);
    check(activation.pinnedBaseCount() == 0,
          "scene generation replacement releases active pins");
    check(!activation.takeRequests(100, requested, &error) && !error.empty(),
          "obsolete generation requests rejected after replacement");

    // 3. Known-but-unavailable production asset: loadable view, plan refused,
    // no octree mutation.
    TreeDocument unavailableDoc;
    check(unavailableDoc.loadFromFile(
              "assets/trees/library/banana-plant/tree-lab-banana-plant-mature.vktree",
              &error),
          "unavailable authored document remains loadable: " + error);
    auto unavailableView = cache->getOrBuildAuthoredModel(
        unavailableDoc, treebiome::Family::Cork, settings, nullptr,
        "RuntimeIntegration");
    check(unavailableView && unavailableView->tree &&
              !unavailableView->materials.empty(),
          "unavailable model view still caches geometry/atlas/binding");
    tree::TreeMaterialStampPlan unavailablePlan;
    check(!tree::TreeMaterialStampPlan::build(
              unavailableView->materials, unavailablePlan, &error) &&
              error.find("musa-acuminata") != std::string::npos,
          "known-unavailable binding refused with species identity");
    Octree unavailableOctree(BoundingCube(glm::vec3(-64.0f), 128.0f), 512.0f);
    const auto before = nodeBrushes(unavailableOctree);
    check(!unavailableView->tree->applyToOctree(
              unavailableOctree, noop, noop, model, unavailablePlan,
              Simplifier(0.05f), settings.treeUvScale, &error) &&
              nodeBrushes(unavailableOctree) == before,
          "known-unavailable plan never mutates octree");

    // 4. Legacy empty binding remains raw-overload compatible.
    tree::TreeParameters legacy = tree::treePresetParameters(tree::TreePreset::Paper3a);
    legacy.meshMinSize = 2.0f;
    check(legacy.materials.empty(), "legacy preset binding is empty");
    tree::TreeMaterialStampPlan emptyPlan;
    check(!tree::TreeMaterialStampPlan::build(legacy.materials, emptyPlan,
                                              &error),
          "empty legacy binding refused by semantic plan");
    tree::TreeHandler legacyHandler;
    legacyHandler.params = legacy;
    legacyHandler.generate();
    Octree legacyOctree(BoundingCube(glm::vec3(-64.0f), 128.0f), 512.0f);
    legacyHandler.applyToOctree(legacyOctree, noop, noop, model, 7,
                                Simplifier(0.05f));
    const std::set<int> legacyBrushes = nodeBrushes(legacyOctree);
    check(legacyBrushes.size() == 1 && *legacyBrushes.begin() == 7,
          "legacy empty-binding raw stamp remains compatible");

    // 5. Material-only authored cache change reuses geometry while new view.
    TreeDocument docB = docA;
    docB.parameters.materials = BotanicalMaterialCatalog::defaultBinding(
        tree::TreeSpeciesId::HolmOak);
    auto viewB = cache->getOrBuildAuthoredModel(
        docB, treebiome::Family::Cork, settings, nullptr,
        "RuntimeIntegration");
    check(viewA && viewB && viewA->geometry.get() == viewB->geometry.get() &&
              viewA->atlasArtifact.get() == viewB->atlasArtifact.get() &&
              viewA->viewKey != viewB->viewKey &&
              viewB->materials == docB.parameters.materials,
          "material-only authored change reuses geometry/atlas with fresh view");

    // 6. Cache cancellation still rejects build without stale caching.
    {
        sceneforest::BiomeTreeCache cancelCache;
        std::atomic<bool> cancel{true};
        auto cancelled = cancelCache.getOrBuildAuthoredModel(
            docA, treebiome::Family::Cork, settings, &cancel,
            "RuntimeIntegration");
        check(!cancelled && cancelCache.memoryCacheEntries() == 0,
              "cancelled authored model build returns null and caches nothing");
    }

    std::printf("tree material runtime integration test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
