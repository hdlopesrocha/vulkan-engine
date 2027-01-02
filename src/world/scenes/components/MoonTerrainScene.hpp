#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/events/IEventHandler.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"
#include "src/world/planetary/MoonTerrainOctree.hpp"

class MoonTerrainScene : public SceneContentBuilder, public IEventHandler {
public:
    MoonTerrainScene();
    explicit MoonTerrainScene(scene::LoadOptions options);
    ~MoonTerrainScene() override;

    void setSceneLayers(
        const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) override;
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    SceneCameraPose cameraPose() const override;

    // Camera-following progressive refinement through the existing event
    // hook (MyApp publishes CameraMovedEvent and drains this handler after the
    // frame has been submitted).
    IEventHandler* eventHandler() override { return this; }
    void rebindEventHandlers(
        const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    Octree* eventLayerOctree() const override;
    bool hasPendingEvents() const override { return pending_; }
    std::vector<std::size_t> processPendingEvents() override;

    void onEvent(const EventPtr& event) override;

    const MoonTerrainOctree* moonOctree() const { return moon_.get(); }
    MoonTerrainOctree* moonOctree() { return moon_.get(); }
    const std::string& error() const { return error_; }
    std::size_t layerIndex() const { return layerIndex_; }

private:
    void applyDocumentConfiguration(const SceneDocument& document);

    std::unique_ptr<MoonTerrainOctree> moon_;
    std::size_t layerIndex_ = 0;
    bool hasLayer_ = false;
    Octree::OctreeNodeDataHandler updateHandler_;
    Octree::OctreeNodeDataHandler deleteHandler_;
    bool pending_ = false;
    glm::vec3 pendingCamera_{0.0f};
    std::string error_;
};
