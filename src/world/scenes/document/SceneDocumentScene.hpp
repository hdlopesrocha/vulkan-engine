#pragma once

#include <memory>
#include <string>
#include <vector>

#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

// Single generic `.vkscene` content builder. There are no per-scene C++
// builders: the document supplies every scene component (authored `objects`,
// a `program`, terrain/forest/landmark/plant recipe parameters or a runtime
// view such as the Test shape picker / Procedural Texture Lab viewer). This
// class dispatches those generic components in deterministic order.
class SceneDocumentScene : public SceneContentBuilder,
                           public sceneforest::SceneForestLateBinding {
public:
    SceneDocumentScene();
    explicit SceneDocumentScene(scene::LoadOptions options);
    ~SceneDocumentScene() override;

    void setSceneLayers(
        const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) override;
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    std::vector<LayerImpostorBinding> layerImpostors() const override;
    std::vector<LayerFoliageBinding> layerFoliage() const override;
    SceneCameraPose cameraPose() const override;

    IEventHandler* eventHandler() override;
    void rebindEventHandlers(
        const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    Octree* eventLayerOctree() const override;
    bool hasPendingEvents() const override;
    std::vector<size_t> processPendingEvents() override;
    std::shared_ptr<sceneforest::SceneForestBuild> takePendingSceneForest()
        override;

    const std::string& error() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
