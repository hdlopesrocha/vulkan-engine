#pragma once

#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/TestScene.hpp"
#include "src/world/scenes/TestObjectCatalog.hpp"

#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/world/scenes/TestShapeMaterials.hpp"
#include <array>

// Test-object scene loader. In single-shape mode it clears the target layers
// and stamps exactly one TestShape at the world origin; otherwise it keeps the
// legacy catalogue layout for backwards compatibility.
class TestSceneLoader : public SceneLoaderCallback, public TestObjectCatalog {
public:
    void setSelectedShape(TestShape shape) { scene_.setShape(shape); }
    void setTextConfig(const TestTextConfig& config) {
        textConfig_ = config;
        TestObjectCatalog::setTextConfig(config);
    }
    const TestTextConfig& textConfig() const { return textConfig_; }
    void setMaterialBrushes(const std::array<int, 2>& brushes) {
        materialBrushes_ = brushes;
    }
    const std::array<int, 2>& materialBrushes() const { return materialBrushes_; }

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers
    ) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& opaqueLayer = *octrees[0];

        Octree::OctreeNodeDataHandler opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler opaqueDeleteHandler;
        if (!updateHandlers.empty()) opaqueUpdateHandler = updateHandlers[0];
        if (!deleteHandlers.empty()) opaqueDeleteHandler = deleteHandlers[0];

        Octree& videoLayer = octrees.size() > 2 && octrees[2] ? *octrees[2] : opaqueLayer;
        Octree::OctreeNodeDataHandler videoUpdateHandler = opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler videoDeleteHandler = opaqueDeleteHandler;
        if (updateHandlers.size() > 2) videoUpdateHandler = updateHandlers[2];
        if (deleteHandlers.size() > 2) videoDeleteHandler = deleteHandlers[2];

        // The SDF raymarch starts every ray from the layer root cube. An empty
        // layer starts at the tiny default [0,30] cube and only grows around
        // the stamp, which can leave the framing camera outside the root;
        // outside-root rays miss / clip parts of the shape. Rebase the target
        // trees to a cube that comfortably contains the camera before the
        // single shape is stamped (the content thread owns the trees here).
        constexpr float kRootHalfExtent = 512.0f;
        auto rebase = [](Octree& tree) {
            tree.setMin(glm::vec3(-kRootHalfExtent));
            tree.setLength(2.0f * kRootHalfExtent);
            tree.reset();
        };
        rebase(opaqueLayer);
        if (&videoLayer != &opaqueLayer) rebase(videoLayer);

        treeFoliage_.reset();
        TestObjectCatalog::setMaterialBrushes(materialBrushes_);
        applySelectedShape(scene_.shape(), opaqueLayer, opaqueUpdateHandler,
                           opaqueDeleteHandler, videoLayer,
                           videoUpdateHandler, videoDeleteHandler);

        if (isTreeShape(scene_.shape())) {
            const tree::TreePreset preset = treePresetForShape(scene_.shape());
            tree::TreeParameters params = treeParams;
            if (preset != tree::TreePreset::Count &&
                params == tree::TreeParameters{}) {
                params = tree::treePresetParameters(preset);
            }
            auto handler = std::make_shared<tree::TreeHandler>();
            handler->params = params;
            handler->generate();

            const glm::vec3 treeRoot =
                -glm::vec3(0.0f, kObjectSize.y * 0.5f, 0.0f);
            Transformation treeModel(kObjectSize * 0.5f, treeRoot, 0, 0, 0);

            auto asset = std::make_shared<LayerFoliage>();
            asset->tree = std::move(handler);
            asset->family = familyForPreset(preset);
            asset->seedBase =
                static_cast<uint32_t>(params.seed) * 2654435761u;
            asset->revision = static_cast<uint64_t>(params.seed) << 32;
            asset->transforms.push_back(treeModel);
            treeFoliage_ = std::move(asset);
        }
    }

    std::vector<LayerFoliageBinding> layerFoliage() const override {
        std::vector<LayerFoliageBinding> bindings;
        if (treeFoliage_) {
            bindings.push_back({0, treeFoliage_});
        }
        return bindings;
    }

    SceneCameraPose cameraPose() const override {
        return TestScene::cameraPose(scene_.shape(), textConfig_);
    }

private:
    static foliage::TreeFamily familyForPreset(tree::TreePreset preset) {
        switch (preset) {
            case tree::TreePreset::Paper8:
                return foliage::TreeFamily::Eucalyptus;
            case tree::TreePreset::Paper6a:
            case tree::TreePreset::Paper6b:
                return foliage::TreeFamily::Pine;
            default:
                return foliage::TreeFamily::CorkOak;
        }
    }

    TestScene scene_;
    TestTextConfig textConfig_;
    std::array<int, 2> materialBrushes_{
        kNoTestMaterialOverride, kNoTestMaterialOverride};
    // Leaves are instanced cards, not SDF volumes. The asset retains the
    // generated tree and the exact stamp transform so MyApp can rebuild cards
    // from the shared foliage settings.
    std::shared_ptr<LayerFoliage> treeFoliage_;
};
