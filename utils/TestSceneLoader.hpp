#pragma once

#include "SceneLoaderCallback.hpp"
#include "TestScene.hpp"
#include "TestObjectCatalog.hpp"

// Test-object scene loader. In single-shape mode it clears the target layers
// and stamps exactly one TestShape at the world origin; otherwise it keeps the
// legacy catalogue layout for backwards compatibility.
class TestSceneLoader : public SceneLoaderCallback, public TestObjectCatalog {
public:
    void setSelectedShape(TestShape shape) { scene_.setShape(shape); }
    TestShape selectedShape() const { return scene_.shape(); }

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

        applySelectedShape(scene_.shape(), opaqueLayer, opaqueUpdateHandler,
                           opaqueDeleteHandler, videoLayer,
                           videoUpdateHandler, videoDeleteHandler);
    }

    SceneCameraPose cameraPose() const override {
        return TestScene::cameraPose(scene_.shape());
    }

private:
    TestScene scene_;
};
