#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "src/core/settings/FoliageSettings.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"
#include "src/world/trees/LayerFoliage.hpp"

// Tree Lab validation scene loader.
//
// The built-in `tree-lab-validation` scene document stores the full 30 species
// x five development stages validation catalogue and seven camera presets. This
// loader instantiates the selected species' five stages (Sapling, Young,
// Mature, Old, Ancient) from the precomputed `.vktree`/`.vkfoliage` library
// assets on five dedicated layers, stamps their SDF skeletons and attaches
// baked impostor/leaf-card assets. A ground slab is placed in the default
// opaque layer unless the active camera requests a root close-up.
//
// Environment selection (all optional):
//   VULKAN_TREE_VALIDATION_SPECIES=<slug|index>  default sceneConfiguration.defaultSpecies
//   VULKAN_TREE_VALIDATION_STAGE=<name|index>    default sceneConfiguration.defaultStage
//   VULKAN_TREE_VALIDATION_VIEW=<name>           default sceneConfiguration.defaultView
//   VULKAN_TREE_VALIDATION_GROUND=0              hide the ground slab
class TreeLabValidationScene : public SceneContentBuilder {
public:
    static constexpr const char* kSceneKind = "tree-lab-validation";
    static constexpr size_t kStageCount = 5;
    static constexpr float kStageSpacing = 18.0f;
    static constexpr const char* kStageLayerNames[kStageCount] = {
        "Tree Lab - Sapling",
        "Tree Lab - Young",
        "Tree Lab - Mature",
        "Tree Lab - Old",
        "Tree Lab - Ancient",
    };

    explicit TreeLabValidationScene(
        const foliage::FoliageSettings& foliage = {},
        std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {});
    ~TreeLabValidationScene() override = default;

    void setSceneLayers(const std::vector<SceneLayerInfo>& layers) override;
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    std::vector<LayerImpostorBinding> layerImpostors() const override;
    std::vector<LayerFoliageBinding> layerFoliage() const override;
    SceneCameraPose cameraPose() const override;

    // Static view resolver used by SceneDocumentScene before startup and by
    // the loader itself for ground visibility.
    static SceneCameraPose cameraPose(const class SceneDocument& document);
    static int selectedSpeciesIndex(const class SceneDocument& document);
    static int selectedStageIndex(const class SceneDocument& document);
    static int selectedCameraIndex(const class SceneDocument& document);
    static glm::vec3 stagePosition(int stageIndex);

private:
    foliage::FoliageSettings foliage_;
    std::shared_ptr<sceneforest::BiomeTreeCache> treeCache_;
    std::string selectedSpecies_;
    std::array<size_t, kStageCount> stageLayerIndices_{};
    size_t groundLayerIndex_ = static_cast<size_t>(-1);
    std::array<std::shared_ptr<const LayerImpostor>, kStageCount>
        stageImpostors_{};
    std::array<std::shared_ptr<const LayerFoliage>, kStageCount>
        stageFoliage_{};
};
