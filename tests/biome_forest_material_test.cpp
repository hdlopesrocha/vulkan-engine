// CPU integration test for BiomeForestBuilder semantic six-slot propagation,
// plan reuse, failure atomicity, activation request dedup and cancellation.
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <iostream>
#include <cstdint>
#include <cstdio>
#include <functional>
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
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/core/math/geometry/Transformation.hpp"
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

void pushFloatBits(std::vector<std::uint64_t>& out, float value) {
    out.push_back(static_cast<std::uint64_t>(
        std::bit_cast<std::uint32_t>(value)));
}

void pushVecBits(std::vector<std::uint64_t>& out, const glm::vec2& v) {
    pushFloatBits(out, v.x);
    pushFloatBits(out, v.y);
}

void pushVecBits(std::vector<std::uint64_t>& out, const glm::vec3& v) {
    pushFloatBits(out, v.x);
    pushFloatBits(out, v.y);
    pushFloatBits(out, v.z);
}

void visitExactNode(Octree& tree, OctreeNode* node, const BoundingCube& cube,
                    std::vector<std::uint64_t>& out) {
    if (!node) return;
    out.push_back(reinterpret_cast<std::uintptr_t>(node));
    out.push_back(node->blockId);
    out.push_back(node->bits);
    out.push_back(node->lod);
    out.push_back(node->chunkLod);
    out.push_back(node->version);
    out.push_back(static_cast<std::uint64_t>(
        static_cast<std::int64_t>(node->getBrush())));
    out.push_back(static_cast<std::uint64_t>(
        static_cast<std::int64_t>(node->getTextureType())));
    pushVecBits(out, node->getData());
    pushVecBits(out, node->getHSV());
    float sdf[8] = {};
    node->copySdf(sdf);
    for (float value : sdf) pushFloatBits(out, value);
    out.push_back(reinterpret_cast<std::uintptr_t>(node->sdfData()));
    OctreeNode* children[8] = {};
    node->getChildren(*tree.allocator, children);
    if (node->blockId != UINT_MAX) {
        ChildBlock* block =
            tree.allocator->childAllocator.getFromIndex(node->blockId);
        out.push_back(reinterpret_cast<std::uintptr_t>(block));
        for (int i = 0; i < 8; ++i) out.push_back(block->children[i]);
    } else {
        out.push_back(0u);
    }
    for (int i = 0; i < 8; ++i) {
        out.push_back(children[i] ? static_cast<std::uint64_t>(i + 1) : 0u);
        if (children[i]) visitExactNode(tree, children[i], cube.getChild(i), out);
    }
}

struct ExactOctreeSnapshot {
    std::vector<std::uint64_t> fields;
    bool operator==(const ExactOctreeSnapshot& other) const {
        return fields == other.fields;
    }
};

ExactOctreeSnapshot exactSnapshot(Octree& tree) {
    ExactOctreeSnapshot snap;
    pushVecBits(snap.fields, tree.getMin());
    pushFloatBits(snap.fields, tree.getLengthX());
    snap.fields.push_back(reinterpret_cast<std::uintptr_t>(tree.root));
    snap.fields.push_back(tree.structureGeneration());
    if (tree.root)
        visitExactNode(tree, tree.root,
                       BoundingCube(tree.getMin(), tree.getLengthX()),
                       snap.fields);
    const OctreeMemoryStats ms = tree.memoryStats();
    snap.fields.push_back(ms.nodeLive);
    snap.fields.push_back(ms.nodeCapacity);
    snap.fields.push_back(ms.nodeBlocks);
    snap.fields.push_back(ms.nodeEmptySlabs);
    snap.fields.push_back(ms.nodeReservedBytes);
    snap.fields.push_back(ms.nodeLiveBytes);
    snap.fields.push_back(ms.childLive);
    snap.fields.push_back(ms.childCapacity);
    snap.fields.push_back(ms.childBlocks);
    snap.fields.push_back(ms.childEmptySlabs);
    snap.fields.push_back(ms.childReservedBytes);
    snap.fields.push_back(ms.childLiveBytes);
    snap.fields.push_back(ms.payloadUnique);
    snap.fields.push_back(ms.payloadLiveReferences);
    snap.fields.push_back(ms.payloadSlots);
    snap.fields.push_back(ms.payloadCapacitySlots);
    snap.fields.push_back(ms.payloadReservedBytes);
    snap.fields.push_back(ms.payloadUsedBytes);
    snap.fields.push_back(ms.activeSlabs);
    snap.fields.push_back(ms.emptySlabs);
    snap.fields.push_back(ms.reservedBytes);
    snap.fields.push_back(ms.usedBytes);
    snap.fields.push_back(ms.liveBytes);
    return snap;
}

void visitCanonicalNode(Octree& tree, OctreeNode* node, const BoundingCube& cube,
                        std::vector<std::uint64_t>& out) {
    if (!node) return;
    pushVecBits(out, cube.getMin());
    pushFloatBits(out, cube.getLengthX());
    out.push_back(node->bits);
    out.push_back(node->lod);
    out.push_back(node->chunkLod);
    out.push_back(node->version);
    out.push_back(static_cast<std::uint64_t>(
        static_cast<std::int64_t>(node->getBrush())));
    out.push_back(static_cast<std::uint64_t>(
        static_cast<std::int64_t>(node->getTextureType())));
    pushVecBits(out, node->getData());
    pushVecBits(out, node->getHSV());
    float sdf[8] = {};
    node->copySdf(sdf);
    for (float value : sdf) pushFloatBits(out, value);
    OctreeNode* children[8] = {};
    node->getChildren(*tree.allocator, children);
    for (int i = 0; i < 8; ++i) {
        if (!children[i]) continue;
        out.push_back(static_cast<std::uint64_t>(i + 1));
        visitCanonicalNode(tree, children[i], cube.getChild(i), out);
    }
    out.push_back(0u);
}

std::vector<std::uint64_t> canonicalSnapshot(Octree& tree) {
    std::vector<std::uint64_t> out;
    pushVecBits(out, tree.getMin());
    pushFloatBits(out, tree.getLengthX());
    if (tree.root)
        visitCanonicalNode(tree, tree.root,
                           BoundingCube(tree.getMin(), tree.getLengthX()), out);
    const OctreeMemoryStats ms = tree.memoryStats();
    out.push_back(ms.nodeLive);
    out.push_back(ms.childLive);
    out.push_back(ms.payloadUnique);
    out.push_back(ms.payloadLiveReferences);
    out.push_back(ms.activeSlabs);
    out.push_back(ms.reservedBytes);
    out.push_back(ms.usedBytes);
    return out;
}

void stampPreExistingBox(Octree& tree) {
    const Transformation model(
        BoundingBox(glm::vec3(-6.0f, 26.0f, -6.0f),
                    glm::vec3(6.0f, 38.0f, 6.0f)),
        0.0f, 0.0f, 0.0f);
    const BoxDistanceFunction function(model, 0.0f);
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    tree.apply(AddSignedDistanceOperation(), function, SimpleBrush(2),
               TriplanarMappingPainter(glm::vec2(1.0f)), 1.5f,
               Simplifier(0.05f), noop, noop);
}

struct ForestTargets {
    std::array<std::unique_ptr<Octree>, sceneforest::kLayerCount> octrees;
    std::array<Octree*, sceneforest::kLayerCount> pointers{};
};

ForestTargets makePrestamedTargets() {
    ForestTargets out;
    for (size_t i = 0; i < out.octrees.size(); ++i) {
        out.octrees[i] = std::make_unique<Octree>(
            BoundingCube(glm::vec3(-1024.0f), 2048.0f), 512.0f);
        stampPreExistingBox(*out.octrees[i]);
        out.pointers[i] = out.octrees[i].get();
    }
    return out;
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


    // 4. Transactional unit stamping: exact rollback/parity, staged asset
    // publication, failure/cancellation diagnostics, retry and preservation
    // of previously committed geometry.
    {
        sceneforest::BuildSettings settings =
            sceneforest::makeBuildSettings(foliage::FoliageSettings{});
        settings.useSpeciesProfiles = false;
        settings.treesPerFamily = 18;
        settings.fullDensity = true;
        settings.treeUvScale = glm::vec2(1.0f, 1.0f);
        const BoundingBox bounds(glm::vec3(-2048.0f), glm::vec3(2048.0f));
        auto cache = std::make_shared<sceneforest::BiomeTreeCache>();
        std::array<size_t, sceneforest::kLayerCount> instanceCounts{};
        {
            ForestTargets probe = makePrestamedTargets();
            const sceneforest::UnitStampTestHook probeHook =
                [&](const char* phase, size_t unitIndex, size_t instanceIndex) {
                    if (std::string(phase) == "before_transaction")
                        instanceCounts[unitIndex] = instanceIndex;
                    return true;
                };
            const sceneforest::Assets probeAssets =
                sceneforest::buildWithTestSeam(
                    terrain, bounds, 64.0f, mapVolume, probe.pointers, cache,
                    settings, nullptr, "ForestTxTest", "probe",
                    glm::vec3(0.0f), 0.0f, {}, probeHook);
            check(probeAssets.instances > 0,
                  "transaction probe forest places instances");
        }
        std::vector<size_t> candidates;
        for (size_t i = 0; i < instanceCounts.size(); ++i)
            if (instanceCounts[i] > 0) candidates.push_back(i);
        std::stable_sort(candidates.begin(), candidates.end(),
                         [&](size_t a, size_t b) {
                             return instanceCounts[a] > instanceCounts[b];
                         });
        check(candidates.size() >= 4,
              "probe finds at least four non-empty forest units",
              std::to_string(candidates.size()));
        if (candidates.size() >= 4) {
            const size_t uFirst = candidates[0];
            const size_t uMiddle = candidates[1];
            const size_t uLast = candidates[2];
            const size_t uAsset = candidates[3];
            check(instanceCounts[uMiddle] >= 2 &&
                      instanceCounts[uLast] >= 2 &&
                      instanceCounts[uAsset] >= 1,
                  "selected forest units have multiple instances",
                  std::to_string(instanceCounts[uMiddle]) + "/" +
                      std::to_string(instanceCounts[uLast]));

            std::array<std::string, sceneforest::kLayerCount> failPhase{};
            std::array<size_t, sceneforest::kLayerCount> failInstance{};
            failPhase[uFirst] = "before_instance";
            failInstance[uFirst] = 0;
            failPhase[uMiddle] = "before_instance";
            failInstance[uMiddle] = 1;
            failPhase[uLast] = "after_instance";
            failInstance[uLast] = instanceCounts[uLast] - 1;
            failPhase[uAsset] = "after_stamps";
            failInstance[uAsset] = instanceCounts[uAsset];

            ForestTargets targets = makePrestamedTargets();
            std::array<ExactOctreeSnapshot, sceneforest::kLayerCount> before;
            for (size_t i = 0; i < targets.octrees.size(); ++i)
                before[i] = exactSnapshot(*targets.octrees[i]);
            const sceneforest::UnitStampTestHook failHook =
                [&](const char* phase, size_t unitIndex, size_t instanceIndex) {
                    if (unitIndex < failPhase.size() &&
                        failPhase[unitIndex] == phase &&
                        failInstance[unitIndex] == instanceIndex)
                        return false;
                    return true;
                };
            std::ostringstream capturedErr;
            std::streambuf* oldErr = std::cerr.rdbuf(capturedErr.rdbuf());
            const sceneforest::Assets failedAssets =
                sceneforest::buildWithTestSeam(
                    terrain, bounds, 64.0f, mapVolume, targets.pointers, cache,
                    settings, nullptr, "ForestTxTest", "failure",
                    glm::vec3(0.0f), 0.0f, {}, failHook);
            std::cerr.rdbuf(oldErr);
            const std::string diagnostics = capturedErr.str();

            bool failedParity = true;
            bool failedAssetsAbsent = true;
            bool failedDiagsPresent = true;
            for (size_t unit : {uFirst, uMiddle, uLast, uAsset}) {
                if (!(before[unit] ==
                      exactSnapshot(*targets.octrees[unit]))) {
                    failedParity = false;
                }
                if (failedAssets.impostors[unit] ||
                    failedAssets.foliage[unit]) {
                    failedAssetsAbsent = false;
                }
                const std::string unitToken =
                    "unitIndex=" + std::to_string(unit);
                if (!containsText(diagnostics, unitToken) ||
                    !containsText(diagnostics, "rollback=completed")) {
                    failedDiagsPresent = false;
                }
            }
            check(failedParity,
                  "first/middle/last/asset-finalize failures restore exact "
                  "pre-unit octree parity (topology/payloads/materials/UV/"
                  "HSV/flags/LOD/version/allocator/revisions)");
            check(failedAssetsAbsent,
                  "failed units publish no impostor or foliage assets");
            check(failedDiagsPresent,
                  "failure diagnostics identify unit index and completed rollback",
                  diagnostics);
            check(containsText(diagnostics,
                               "operation=before_instance") &&
                      containsText(diagnostics,
                                  "operation=after_instance") &&
                      containsText(diagnostics,
                                  "operation=asset_finalize") &&
                      !containsText(diagnostics, "rollback=FAILED"),
                  "failure diagnostics identify operation and clean rollback");
            bool successfulUnitCommitted = false;
            for (size_t unit = 0; unit < targets.octrees.size(); ++unit) {
                if (unit == uFirst || unit == uMiddle || unit == uLast ||
                    unit == uAsset)
                    continue;
                if (!(before[unit] == exactSnapshot(*targets.octrees[unit])) &&
                    failedAssets.impostors[unit] &&
                    failedAssets.foliage[unit]) {
                    successfulUnitCommitted = true;
                    break;
                }
            }
            check(successfulUnitCommitted,
                  "unrelated units commit assets and octree stamps while "
                  "failed units roll back");
            check(!failedAssets.impostors[uMiddle] &&
                      !failedAssets.foliage[uMiddle] &&
                      !failedAssets.impostors[uAsset] &&
                      !failedAssets.foliage[uAsset],
                  "failed units discard staged assets before publication");

            // Cancellation before mutation and after first stamped instance.
            {
                ForestTargets cancelTargets = makePrestamedTargets();
                std::array<ExactOctreeSnapshot, sceneforest::kLayerCount>
                    cancelBefore;
                for (size_t i = 0; i < cancelTargets.octrees.size(); ++i)
                    cancelBefore[i] =
                        exactSnapshot(*cancelTargets.octrees[i]);
                std::atomic<bool> cancel{true};
                const sceneforest::Assets cancelledAssets =
                    sceneforest::buildWithTestSeam(
                        terrain, bounds, 64.0f, mapVolume,
                        cancelTargets.pointers, cache, settings, &cancel,
                        "ForestTxTest", "cancel-before", glm::vec3(0.0f),
                        0.0f, {}, {});
                bool beforeParity = true;
                bool beforeAssetsAbsent = true;
                for (size_t i = 0; i < cancelTargets.octrees.size(); ++i) {
                    if (!(cancelBefore[i] ==
                          exactSnapshot(*cancelTargets.octrees[i])))
                        beforeParity = false;
                    if (cancelledAssets.impostors[i] ||
                        cancelledAssets.foliage[i])
                        beforeAssetsAbsent = false;
                }
                check(beforeParity,
                      "cancellation before first stamp leaves every octree "
                      "exactly unchanged");
                check(beforeAssetsAbsent,
                      "cancellation before mutation publishes no assets");
            }
            {
                ForestTargets cancelTargets = makePrestamedTargets();
                const ExactOctreeSnapshot cancelBaseline =
                    exactSnapshot(*cancelTargets.octrees[uMiddle]);
                std::atomic<bool> cancel{false};
                const sceneforest::UnitStampTestHook cancelHook =
                    [&](const char* phase, size_t unitIndex,
                        size_t instanceIndex) {
                        if (unitIndex == uMiddle &&
                            std::string(phase) == "after_instance" &&
                            instanceIndex == 0) {
                            cancel.store(true, std::memory_order_release);
                        }
                        return true;
                    };
                std::ostringstream cancelErr;
                std::streambuf* oldCancelErr = std::cerr.rdbuf(cancelErr.rdbuf());
                const sceneforest::Assets cancelledAssets =
                    sceneforest::buildWithTestSeam(
                        terrain, bounds, 64.0f, mapVolume,
                        cancelTargets.pointers, cache, settings, &cancel,
                        "ForestTxTest", "cancel-after", glm::vec3(0.0f),
                        0.0f, {}, cancelHook);
                std::cerr.rdbuf(oldCancelErr);
                check(cancelBaseline ==
                          exactSnapshot(*cancelTargets.octrees[uMiddle]),
                      "cancellation after a stamped instance rolls back every "
                      "unit-octree mutation bit-exactly");
                check(!cancelledAssets.impostors[uMiddle] &&
                          !cancelledAssets.foliage[uMiddle],
                      "post-mutation cancellation discards unit assets");
                check(containsText(cancelErr.str(), "operation=cancel") &&
                          containsText(cancelErr.str(), "rollback=completed"),
                      "post-mutation cancellation reports completed rollback",
                      cancelErr.str());
            }

            // Retry success after rollback must match a deterministic reference
            // build for the previously failed unit (no duplicate/stale nodes).
            {
                ForestTargets referenceTargets = makePrestamedTargets();
                const sceneforest::Assets referenceAssets =
                    sceneforest::buildWithTestSeam(
                        terrain, bounds, 64.0f, mapVolume,
                        referenceTargets.pointers, cache, settings, nullptr,
                        "ForestTxTest", "reference", glm::vec3(0.0f), 0.0f,
                        {}, {});
                const std::vector<std::uint64_t> referenceCanonical =
                    canonicalSnapshot(*referenceTargets.octrees[uMiddle]);

                ForestTargets retryTargets = makePrestamedTargets();
                const ExactOctreeSnapshot retryBaseline =
                    exactSnapshot(*retryTargets.octrees[uMiddle]);
                const sceneforest::UnitStampTestHook failMiddle =
                    [&](const char* phase, size_t unitIndex,
                        size_t instanceIndex) {
                        return !(unitIndex == uMiddle &&
                                 std::string(phase) == "before_instance" &&
                                 instanceIndex == 1);
                    };
                const sceneforest::Assets failedOnce =
                    sceneforest::buildWithTestSeam(
                        terrain, bounds, 64.0f, mapVolume,
                        retryTargets.pointers, cache, settings, nullptr,
                        "ForestTxTest", "retry-fail", glm::vec3(0.0f), 0.0f,
                        {}, failMiddle);
                check(retryBaseline ==
                          exactSnapshot(*retryTargets.octrees[uMiddle]) &&
                          !failedOnce.impostors[uMiddle] &&
                          !failedOnce.foliage[uMiddle],
                      "retry precondition failure rolls back and discards assets");
                const sceneforest::Assets retriedAssets =
                    sceneforest::buildWithTestSeam(
                        terrain, bounds, 64.0f, mapVolume,
                        retryTargets.pointers, cache, settings, nullptr,
                        "ForestTxTest", "retry-success", glm::vec3(0.0f),
                        0.0f, {}, {});
                check(canonicalSnapshot(*retryTargets.octrees[uMiddle]) ==
                          referenceCanonical &&
                          retriedAssets.impostors[uMiddle] &&
                          retriedAssets.foliage[uMiddle] &&
                          referenceAssets.impostors[uMiddle],
                      "retry failed unit succeeds deterministically without "
                      "duplicate nodes or stale assets");
            }
        }
    }

    std::printf("biome forest material test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
