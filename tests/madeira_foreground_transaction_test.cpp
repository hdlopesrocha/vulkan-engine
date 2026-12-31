// CPU-only Madeira cinematic foreground transactional stamping contract:
// exact rollback after post-mutation failure/cancellation, atomic asset
// publication, preflight/legacy preservation, retry and preservation of
// previously committed foreground units.
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/scenes/components/MadeiraCinematicScene.hpp"
#include "src/world/trees/TreeMaterialStampPlan.hpp"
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

struct ExactSnapshot {
    std::vector<std::uint64_t> fields;
    bool operator==(const ExactSnapshot& other) const {
        return fields == other.fields;
    }
};

ExactSnapshot snapshot(Octree& tree) {
    ExactSnapshot snap;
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

void stampPreExistingBox(Octree& tree) {
    const Transformation model(
        BoundingBox(glm::vec3(-6.0f, -6.0f, -6.0f),
                    glm::vec3(6.0f, 6.0f, 6.0f)),
        0.0f, 0.0f, 0.0f);
    const BoxDistanceFunction function(model, 0.0f);
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    tree.apply(AddSignedDistanceOperation(), function, SimpleBrush(2),
               TriplanarMappingPainter(glm::vec2(1.0f)), 1.5f,
               Simplifier(0.05f), noop, noop);
}

std::vector<SceneContentBuilder::LayerImpostorBinding> impostorBindings(
    const MadeiraCinematicScene& scene, size_t layerIndex) {
    std::vector<SceneContentBuilder::LayerImpostorBinding> out;
    for (const auto& b : scene.layerImpostors())
        if (b.layerIndex == layerIndex) out.push_back(b);
    return out;
}

std::vector<SceneContentBuilder::LayerFoliageBinding> foliageBindings(
    const MadeiraCinematicScene& scene, size_t layerIndex) {
    std::vector<SceneContentBuilder::LayerFoliageBinding> out;
    for (const auto& b : scene.layerFoliage())
        if (b.layerIndex == layerIndex) out.push_back(b);
    return out;
}

treebiome::Family familyForSpecies(tree::TreeSpeciesId species) {
    switch (species) {
        case tree::TreeSpeciesId::MaritimePine:
        case tree::TreeSpeciesId::StonePine:
        case tree::TreeSpeciesId::Cypress:
        case tree::TreeSpeciesId::GenericConifer:
        case tree::TreeSpeciesId::MadeiraJuniper:
            return treebiome::Family::Pine;
        case tree::TreeSpeciesId::Willow:
        case tree::TreeSpeciesId::Olive:
        case tree::TreeSpeciesId::Eucalyptus:
        case tree::TreeSpeciesId::MadeiraHeather:
            return treebiome::Family::Eucalyptus;
        default:
            return treebiome::Family::Cork;
    }
}

struct Fixture {
    std::shared_ptr<sceneforest::BiomeTreeCache> cache;
    std::shared_ptr<const sceneforest::BiomeTreeModel> model;
    tree::TreeMaterialStampPlan plan;
    std::vector<treeimpostor::Spot> spots;
    std::unique_ptr<Octree> target;
    glm::vec3 rootMin{-128.0f, -128.0f, -128.0f};
    float rootSize = 256.0f;
    std::shared_ptr<MadeiraCinematicScene> scene;
    std::vector<SceneContentBuilder::SceneLayerInfo> layers;

    Fixture() {
        cache = std::make_shared<sceneforest::BiomeTreeCache>();
        TreeDocument doc;
        std::string error;
        check(doc.loadFromFile("assets/trees/cork-oak-young.vktree", &error),
              "Madeira test authored tree loads: " + error);
        sceneforest::BuildSettings settings =
            sceneforest::makeBuildSettings(foliage::FoliageSettings{});
        settings.treeUvScale = glm::vec2(1.0f, 1.0f);
        model = cache->getOrBuildAuthoredModel(
            doc, familyForSpecies(doc.parameters.species), settings, nullptr,
            "MadeiraTxTest");
        check(model && model->tree && model->atlas,
              "Madeira test model resolves geometry and atlas");
        check(model && tree::TreeMaterialStampPlan::build(
                           model->materials, plan, &error),
              "Madeira test semantic plan preflights: " + error);
        spots = {
            treeimpostor::Spot{glm::vec3(0.0f, 0.0f, 0.0f),
                               glm::vec3(0.0f, 1.0f, 0.0f), 0.0f, 1.0f, -1, 0},
            treeimpostor::Spot{glm::vec3(10.0f, 0.0f, 0.0f),
                               glm::vec3(0.0f, 1.0f, 0.0f), 0.5f, 1.0f, -1, 0},
            treeimpostor::Spot{glm::vec3(-10.0f, 0.0f, 0.0f),
                               glm::vec3(0.0f, 1.0f, 0.0f), 1.0f, 1.0f, -1, 0},
        };
        target = std::make_unique<Octree>(
            BoundingCube(rootMin, rootSize), 512.0f);
        stampPreExistingBox(*target);
        scene = std::make_shared<MadeiraCinematicScene>(
            foliage::FoliageSettings{}, cache);
        for (size_t i = 0; i < 24; ++i)
            layers.push_back({static_cast<Layer::Id>(i),
                              "layer-" + std::to_string(i)});
        layers[10].name = MadeiraCinematicScene::kTropicalLayerName;
        layers[11].name = MadeiraCinematicScene::kBananaLayerName;
        layers[12].name = MadeiraCinematicScene::kRiparianLayerName;
        scene->setSceneLayers(layers);
    }

    bool stamp(size_t layer, size_t layerIndex, Octree& oct, bool semantic,
               bool resetTargetLayer, std::atomic<bool>* cancel,
               const MadeiraCinematicScene::ForegroundUnitTestHook* hook,
               std::string* error,
               int trunkMaterial = -1) {
        return scene->stampForegroundUnitForTest(
            layer, layerIndex, oct, "Madeira Test Unit",
            "cork-oak-young.vktree", true, treebiome::Family::Cork, model,
            spots, semantic ? &plan : nullptr, semantic, trunkMaterial,
            rootMin, rootSize, resetTargetLayer, cancel, hook, error);
    }
};

} // namespace

int main() {
    using namespace tree;
    // 1. First Madeira instance stamps, second fails -> exact rollback,
    // no unit assets, clear diagnostics, retry succeeds atomically.
    {
        Fixture f;
        int callbacks = 0;
        f.target->setMutationCallback(
            [&](const Octree&, const std::vector<BoundingCube>&) {
                ++callbacks;
            });
        const ExactSnapshot before = snapshot(*f.target);
        const MadeiraCinematicScene::ForegroundUnitTestHook failSecond =
            [](const char* phase, size_t, size_t instance) {
                return !(std::string(phase) == "before_instance" &&
                         instance == 1);
            };
        std::ostringstream capturedErr;
        std::streambuf* oldErr = std::cerr.rdbuf(capturedErr.rdbuf());
        std::string error;
        const bool ok = f.stamp(0, 10, *f.target, true, false, nullptr,
                                &failSecond, &error);
        std::cerr.rdbuf(oldErr);
        check(!ok, "Madeira second-instance failure reports false");
        check(before == snapshot(*f.target),
              "Madeira first-instance octree writes rolled back bit-exactly");
        check(callbacks == 0,
              "rolled-back Madeira transaction emits no mutation callback");
        check(impostorBindings(*f.scene, 10).empty() &&
                  foliageBindings(*f.scene, 10).empty(),
              "failed Madeira unit publishes no foliage/impostor bindings");
        const std::string diagnostics = capturedErr.str();
        check(diagnostics.find("operation=before_instance") !=
                      std::string::npos &&
                  diagnostics.find("instance=1") != std::string::npos &&
                  diagnostics.find("rollback=completed") != std::string::npos,
              "Madeira failure diagnostics identify instance/operation/rollback",
              diagnostics);

        // Retry the same unit; success publishes both assets atomically.
        const int beforeStructure = static_cast<int>(
            f.target->structureGeneration());
        std::ostringstream retryOut;
        std::streambuf* oldOut = std::cout.rdbuf(retryOut.rdbuf());
        error.clear();
        const bool retryOk = f.stamp(0, 10, *f.target, true, false, nullptr,
                                     nullptr, &error);
        std::cout.rdbuf(oldOut);
        check(retryOk && error.empty(),
              "Madeira failed unit retry succeeds: " + error);
        check(snapshot(*f.target) != before &&
                  f.target->structureGeneration() >
                      static_cast<uint64_t>(beforeStructure) &&
                  callbacks >= 1,
              "Madeira retry commits octree mutation and notification");
        const auto imp = impostorBindings(*f.scene, 10);
        const auto fol = foliageBindings(*f.scene, 10);
        check(imp.size() == 1 && imp[0].impostor &&
                  imp[0].impostor->instances.size() == f.spots.size() &&
                  fol.size() == 1 && fol[0].foliage &&
                  fol[0].foliage->transforms.size() == f.spots.size(),
              "Madeira retry publishes complete impostor and foliage assets");
        check(retryOut.str().find("unit transaction") != std::string::npos,
              "Madeira transaction journal/timing metric is reported",
              retryOut.str());
    }

    // 2. Cancellation before first stamp and after one stamped instance.
    {
        Fixture f;
        const ExactSnapshot before = snapshot(*f.target);
        std::atomic<bool> cancel{true};
        std::string error;
        check(!f.stamp(0, 10, *f.target, true, false, &cancel, nullptr,
                       &error),
              "Madeira pre-mutation cancellation returns false");
        check(before == snapshot(*f.target) &&
                  impostorBindings(*f.scene, 10).empty() &&
                  foliageBindings(*f.scene, 10).empty(),
              "Madeira pre-mutation cancellation leaves octree/assets unchanged");
        cancel.store(false, std::memory_order_release);
        const MadeiraCinematicScene::ForegroundUnitTestHook cancelAfter =
            [&](const char* phase, size_t, size_t instance) {
                if (std::string(phase) == "after_instance" &&
                    instance == 0)
                    cancel.store(true, std::memory_order_release);
                return true;
            };
        std::ostringstream capturedErr;
        std::streambuf* oldErr = std::cerr.rdbuf(capturedErr.rdbuf());
        const bool ok = f.stamp(0, 10, *f.target, true, false, &cancel,
                                &cancelAfter, &error);
        std::cerr.rdbuf(oldErr);
        check(!ok && before == snapshot(*f.target),
              "Madeira post-mutation cancellation rolls back bit-exactly");
        check(impostorBindings(*f.scene, 10).empty() &&
                  foliageBindings(*f.scene, 10).empty() &&
                  capturedErr.str().find("operation=cancel") !=
                      std::string::npos &&
                  capturedErr.str().find("rollback=completed") !=
                      std::string::npos,
              "Madeira post-mutation cancellation discards assets and reports rollback",
              capturedErr.str());
    }

    // 3. Asset finalization failure after all stamps; legacy raw path failure
    // and success; semantic preflight failure before mutation.
    {
        Fixture f;
        const ExactSnapshot before = snapshot(*f.target);
        const MadeiraCinematicScene::ForegroundUnitTestHook failAsset =
            [](const char* phase, size_t, size_t) {
                return std::string(phase) != "after_stamps";
            };
        std::string error;
        std::ostringstream capturedErr;
        std::streambuf* oldErr = std::cerr.rdbuf(capturedErr.rdbuf());
        const bool assetOk = f.stamp(0, 10, *f.target, true, false, nullptr,
                                     &failAsset, &error);
        std::cerr.rdbuf(oldErr);
        check(!assetOk && before == snapshot(*f.target) &&
                  impostorBindings(*f.scene, 10).empty() &&
                  foliageBindings(*f.scene, 10).empty() &&
                  capturedErr.str().find("operation=asset_finalize") !=
                      std::string::npos &&
                  capturedErr.str().find("rollback=completed") !=
                      std::string::npos,
              "Madeira asset-finalization failure rolls back all stamped writes",
              capturedErr.str());

        // Legacy raw path failure after first instance rolls back.
        const MadeiraCinematicScene::ForegroundUnitTestHook failLegacy =
            [](const char* phase, size_t, size_t instance) {
                return !(std::string(phase) == "before_instance" &&
                         instance == 1);
            };
        error.clear();
        check(!f.stamp(1, 11, *f.target, false, false, nullptr,
                       &failLegacy, &error, 7) &&
                  before == snapshot(*f.target) &&
                  impostorBindings(*f.scene, 11).empty() &&
                  foliageBindings(*f.scene, 11).empty(),
              "Madeira legacy raw failure rolls back and publishes nothing");

        // Legacy raw success publishes assets and uses trunkMaterial.
        error.clear();
        check(f.stamp(1, 11, *f.target, false, false, nullptr, nullptr,
                      &error, 7),
              "Madeira legacy raw transactional success: " + error);
        check(!impostorBindings(*f.scene, 11).empty() &&
                  !foliageBindings(*f.scene, 11).empty(),
              "Madeira legacy raw success publishes unit assets");

        // Semantic preflight failure is before transaction: unchanged.
        Octree untouched(BoundingCube(f.rootMin, f.rootSize), 512.0f);
        stampPreExistingBox(untouched);
        const ExactSnapshot untouchedBefore = snapshot(untouched);
        error.clear();
        const bool preflightOk =
            f.scene->stampForegroundUnitForTest(
                2, 12, untouched, "Madeira Test Unit", "source", true,
                treebiome::Family::Cork, f.model, f.spots, nullptr, true,
                -1, f.rootMin, f.rootSize, false, nullptr, nullptr, &error);
        check(!preflightOk && untouchedBefore == snapshot(untouched) &&
                  impostorBindings(*f.scene, 12).empty() &&
                  error.find("material_preflight") != std::string::npos &&
                  error.find("rollback=not-required") != std::string::npos,
              "Madeira semantic preflight failure leaves octree/assets unchanged",
              error);
    }

    // 4. Previously committed unit preserved while another unit fails; reset
    // production path commits once.
    {
        Fixture f;
        Octree second(BoundingCube(f.rootMin, f.rootSize), 512.0f);
        stampPreExistingBox(second);
        const ExactSnapshot committedBefore = snapshot(*f.target);
        std::string error;
        check(f.stamp(0, 10, *f.target, true, false, nullptr, nullptr,
                      &error),
              "Madeira first foreground unit commits: " + error);
        const ExactSnapshot committedAfter = snapshot(*f.target);
        const auto committedImpostors = impostorBindings(*f.scene, 10);
        const auto committedFoliage = foliageBindings(*f.scene, 10);
        check(!committedImpostors.empty() && !committedFoliage.empty() &&
                  committedAfter != committedBefore,
              "Madeira committed unit owns assets and octree writes");

        const MadeiraCinematicScene::ForegroundUnitTestHook failSecond =
            [](const char* phase, size_t, size_t instance) {
                return !(std::string(phase) == "before_instance" &&
                         instance == 1);
            };
        const ExactSnapshot secondBefore = snapshot(second);
        check(!f.stamp(1, 11, second, true, false, nullptr, &failSecond,
                       &error) &&
                  secondBefore == snapshot(second) &&
                  impostorBindings(*f.scene, 11).empty() &&
                  foliageBindings(*f.scene, 11).empty(),
              "Madeira failing unit rolls back without corrupting committed unit");
        check(committedAfter == snapshot(*f.target) &&
                  impostorBindings(*f.scene, 10).size() == 1 &&
                  foliageBindings(*f.scene, 10).size() == 1,
              "Madeira previously committed unit assets/octree remain exact");

        // Production resetTargetLayer=true path succeeds and publishes.
        Octree resetTarget(BoundingCube(f.rootMin, f.rootSize), 512.0f);
        error.clear();
        check(f.stamp(2, 12, resetTarget, true, true, nullptr, nullptr,
                      &error),
              "Madeira reset-layer transactional success: " + error);
        check(!impostorBindings(*f.scene, 12).empty() &&
                  !foliageBindings(*f.scene, 12).empty(),
              "Madeira reset-layer success publishes unit assets");
    }

    std::printf("madeira foreground transaction test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
