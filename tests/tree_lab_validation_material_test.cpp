// CPU contract test for TreeLabValidationScene six-slot semantic stamping,
// custom validation minimum size, transforms/height scaling, atlas/foliage
// preservation, ground slab/camera selection and unavailable-species isolation.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/scenes/components/TreeLabValidationScene.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeImpostor.hpp"
#include "src/world/trees/TreeMaterialStampPlan.hpp"
#include "src/world/trees/TreeValidationCatalog.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/document/TreeDocumentLibrary.hpp"
#include "src/world/trees/foliage/FoliageSystem.hpp"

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

struct NodeSnapshot {
    std::array<float, 3> center{};
    int brush = 0;
    std::array<float, 8> sdf{};

    bool operator==(const NodeSnapshot& other) const {
        return center == other.center && brush == other.brush &&
               sdf == other.sdf;
    }
};

template <typename Fn>
void visitNode(Octree& tree, OctreeNode* node, const BoundingCube& cube,
               Fn&& fn) {
    if (!node) return;
    fn(*node, cube);
    OctreeNode* children[8] = {};
    node->getChildren(*tree.allocator, children);
    for (int i = 0; i < 8; ++i) {
        if (children[i])
            visitNode(tree, children[i], cube.getChild(i), fn);
    }
}

std::vector<NodeSnapshot> snapshot(Octree& tree) {
    std::vector<NodeSnapshot> out;
    if (!tree.root) return out;
    const BoundingCube root(tree.getMin(), tree.getLengthX());
    visitNode(tree, tree.root, root,
              [&](OctreeNode& node, const BoundingCube& cube) {
                  NodeSnapshot snap;
                  const glm::vec3 c = cube.getCenter();
                  snap.center = {c.x, c.y, c.z};
                  snap.brush = node.getBrush();
                  float sdf[8] = {};
                  node.copySdf(sdf);
                  for (int i = 0; i < 8; ++i)
                      snap.sdf[static_cast<size_t>(i)] = sdf[i];
                  out.push_back(snap);
              });
    return out;
}

std::set<int> brushesOf(const std::vector<NodeSnapshot>& nodes) {
    std::set<int> out;
    for (const NodeSnapshot& node : nodes) {
        if (node.brush != DISCARD_BRUSH_INDEX) out.insert(node.brush);
    }
    return out;
}

class ValidationFixture {
public:
    ValidationFixture() {
        std::string error;
        check(sceneDoc_.loadFromFile("assets/scenes/tree-lab-validation.vkscene",
                                     &error),
              "validation scene document loads: " + error);
        for (size_t i = 0; i < octrees_.size(); ++i) {
            octrees_[i] = std::make_unique<Octree>(
                BoundingCube(glm::vec3(-64.0f), 128.0f), 512.0f);
            pointers_.push_back(octrees_[i].get());
        }
        update_.resize(octrees_.size(), [](const OctreeNodeData&) {});
        remove_.resize(octrees_.size(), [](const OctreeNodeData&) {});
        layers_.push_back({0, "Opaque"});
        for (size_t stage = 0; stage < TreeLabValidationScene::kStageCount;
             ++stage) {
            layers_.push_back(
                {static_cast<Layer::Id>(stage + 1),
                 TreeLabValidationScene::kStageLayerNames[stage]});
        }
    }

    void load(TreeLabValidationScene& scene) {
        scene.setSceneDocument(
            std::make_shared<SceneDocument>(sceneDoc_));
        scene.setSceneLayers(layers_);
        scene.loadScene(pointers_, update_, remove_);
    }

    std::array<std::unique_ptr<Octree>, 6> octrees_;
    std::vector<Octree::OctreeNodeDataHandler> update_;
    std::vector<Octree::OctreeNodeDataHandler> remove_;
    std::vector<SceneContentBuilder::SceneLayerInfo> layers_;
    std::vector<Octree*> pointers_{};

private:
    SceneDocument sceneDoc_;
};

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

} // namespace

int main() {
    // Available species: all five stages stamp with semantic plan + custom
    // validation minimum size; transforms/impostor/foliage/ground preserved.
    {
        setenv("VULKAN_TREE_VALIDATION_SPECIES", "cork-oak", 1);
        setenv("VULKAN_TREE_VALIDATION_VIEW", "three-quarter", 1);
        unsetenv("VULKAN_TREE_VALIDATION_GROUND");
        auto cache = std::make_shared<sceneforest::BiomeTreeCache>();
        ValidationFixture fixture;
        TreeLabValidationScene scene(foliage::FoliageSettings{}, cache);
        std::ostringstream capturedErr;
        std::streambuf* oldErr = std::cerr.rdbuf(capturedErr.rdbuf());
        fixture.load(scene);
        std::cerr.rdbuf(oldErr);

        const auto stageBindings = scene.layerFoliage();
        const auto stageImpostors = scene.layerImpostors();
        check(stageBindings.size() ==
                  TreeLabValidationScene::kStageCount,
              "all five validation stages publish foliage assets");
        check(stageImpostors.size() ==
                  TreeLabValidationScene::kStageCount,
              "all five validation stages publish impostor assets");
        check(!snapshot(*fixture.octrees_[0]).empty(),
              "validation ground slab remains stamped");

        const auto entries = tree::TreeValidationCatalog::entries();
        const tree::TreeSpeciesId species = tree::TreeSpeciesId::CorkOak;
        const auto binding =
            BotanicalMaterialCatalog::defaultBinding(species);
        tree::TreeMaterialStampPlan expectedPlan;
        std::string planError;
        check(tree::TreeMaterialStampPlan::build(binding, expectedPlan,
                                                 &planError),
              "validation species binding builds semantic plan: " + planError);
        const std::set<int> allowed(expectedPlan.brushes().begin(),
                                    expectedPlan.brushes().end());
        for (size_t stage = 0; stage < TreeLabValidationScene::kStageCount;
             ++stage) {
            const auto nodes = snapshot(*fixture.octrees_[stage + 1]);
            const auto brushes = brushesOf(nodes);
            check(!nodes.empty() && !brushes.empty(),
                  "validation stage " + std::to_string(stage) +
                      " stamp is non-empty");
            bool subset = true;
            for (int brush : brushes) {
                if (!allowed.count(brush)) subset = false;
            }
            check(subset,
                  "validation stage node brushes belong to six-slot plan");
            // The stage transform uses stagePosition and instance scale.
            const auto bindings = scene.layerFoliage();
            const auto it = std::find_if(
                bindings.begin(), bindings.end(),
                [&](const SceneContentBuilder::LayerFoliageBinding& b) {
                    return b.layerIndex == stage + 1;
                });
            check(it != bindings.end() && it->foliage,
                  "validation stage foliage binding found");
            if (it != bindings.end() && it->foliage &&
                it->foliage->transforms.size() == 1) {
                const auto& t = it->foliage->transforms.front();
                const glm::vec3 expectedPos =
                    TreeLabValidationScene::stagePosition(
                        static_cast<int>(stage));
                check(t.translate == expectedPos && t.quaternion.w == 1.0f,
                      "validation stage transform position/yaw preserved");
                const auto impostorBindings = scene.layerImpostors();
                const auto imp = std::find_if(
                    impostorBindings.begin(), impostorBindings.end(),
                    [&](const SceneContentBuilder::LayerImpostorBinding& b) {
                        return b.layerIndex == stage + 1;
                    });
                check(imp != impostorBindings.end() && imp->impostor &&
                          !imp->impostor->instances.empty() &&
                          t.scale.x == imp->impostor->instances.front().scale,
                      "validation stage height scale matches impostor instance scale");
            }
        }
        // Explicit min-size/radius semantics: manually stamp the same stage
        // document/model/transform with the validation formula and compare
        // octrees exactly.
        {
            TreeDocument document;
            std::string loadError;
            check(document.loadFromFile(
                      TreeDocumentLibrary::resolveDocumentPath(
                          entries[0].treePath),
                      &loadError),
                  "validation stage source loads for parity: " + loadError);
            tree::TreeMaterialStampPlan plan;
            check(tree::TreeMaterialStampPlan::build(
                      document.parameters.materials, plan, &planError),
                  "validation stage plan builds for parity: " + planError);
            sceneforest::BuildSettings settings =
                sceneforest::makeBuildSettings(foliage::FoliageSettings{});
            settings.treeUvScale = glm::vec2(1.0f, 1.0f);
            auto model = cache->getOrBuildAuthoredModel(
                document, familyForSpecies(document.parameters.species),
                settings, nullptr, "ValidationParity");
            check(model != nullptr, "validation parity model available");
            // Recover stage transform from foliage binding (same transform
            // passed to semantic stamp).
            const auto bindings = scene.layerFoliage();
            Transformation transform;
            bool found = false;
            for (const auto& b : bindings) {
                if (b.layerIndex == 1 && b.foliage &&
                    !b.foliage->transforms.empty()) {
                    transform = b.foliage->transforms.front();
                    found = true;
                }
            }
            if (model && found) {
                Octree manual(BoundingCube(glm::vec3(-64.0f), 128.0f), 512.0f);
                Octree::OctreeNodeDataHandler noop =
                    [](const OctreeNodeData&) {};
                const float minSize = std::clamp(
                    document.worldHeight * 0.04f, 0.25f, 0.65f);
                std::string stampError;
                check(model->tree->applyToOctree(
                          manual, noop, noop, transform, plan,
                          Simplifier(0.05f), settings.treeUvScale,
                          &stampError, minSize),
                      "manual validation semantic stamp succeeds: " + stampError);
                check(snapshot(manual) == snapshot(*fixture.octrees_[1]),
                      "validation stage matches explicit min-size semantic stamp exactly");
            }
        }
    }

    // Unavailable species: all stages fail independently, no stage assets or
    // partial octree nodes; ground remains.
    {
        setenv("VULKAN_TREE_VALIDATION_SPECIES", "banana-plant", 1);
        auto cache = std::make_shared<sceneforest::BiomeTreeCache>();
        ValidationFixture fixture;
        TreeLabValidationScene scene(foliage::FoliageSettings{}, cache);
        std::ostringstream capturedErr;
        std::streambuf* oldErr = std::cerr.rdbuf(capturedErr.rdbuf());
        fixture.load(scene);
        std::cerr.rdbuf(oldErr);
        bool allStagesEmpty = true;
        for (size_t stage = 0; stage < TreeLabValidationScene::kStageCount;
             ++stage) {
            if (!brushesOf(snapshot(*fixture.octrees_[stage + 1])).empty())
                allStagesEmpty = false;
        }
        check(allStagesEmpty,
              "unavailable validation species leaves all stage octrees empty");
        check(scene.layerImpostors().empty() && scene.layerFoliage().empty(),
              "unavailable validation species publishes no stage assets");
        check(!snapshot(*fixture.octrees_[0]).empty(),
              "ground slab still stamped when tree stages unavailable");
        const std::string diagnostics = capturedErr.str();
        check(diagnostics.find("semantic material preflight failed") !=
                  std::string::npos &&
                  diagnostics.find("slot 'trunkBark'") !=
                      std::string::npos &&
                  diagnostics.find("bark.musa-acuminata") !=
                      std::string::npos &&
                  diagnostics.find("musa-acuminata") != std::string::npos,
              "unavailable validation diagnostics identify slot, key and species",
              diagnostics);
    }

    // Ground hide/root camera and stage/camera selectors preserved.
    {
        setenv("VULKAN_TREE_VALIDATION_SPECIES", "cork-oak", 1);
        setenv("VULKAN_TREE_VALIDATION_VIEW", "closeup-root", 1);
        auto cache = std::make_shared<sceneforest::BiomeTreeCache>();
        ValidationFixture fixture;
        TreeLabValidationScene scene(foliage::FoliageSettings{}, cache);
        fixture.load(scene);
        check(brushesOf(snapshot(*fixture.octrees_[0])).empty(),
              "ground slab hidden for root close-up camera");
        setenv("VULKAN_TREE_VALIDATION_VIEW", "three-quarter", 1);
        setenv("VULKAN_TREE_VALIDATION_GROUND", "0", 1);
        ValidationFixture fixture2;
        TreeLabValidationScene scene2(foliage::FoliageSettings{}, cache);
        fixture2.load(scene2);
        check(brushesOf(snapshot(*fixture2.octrees_[0])).empty(),
              "VULKAN_TREE_VALIDATION_GROUND=0 hides ground slab");
        unsetenv("VULKAN_TREE_VALIDATION_GROUND");
    }

    unsetenv("VULKAN_TREE_VALIDATION_SPECIES");
    unsetenv("VULKAN_TREE_VALIDATION_VIEW");
    std::printf("tree lab validation material test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
