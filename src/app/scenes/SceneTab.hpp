#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <string>

#include "src/world/trees/TreeParameters.hpp"
#include "src/core/math/Camera.hpp"
#include "src/core/types/TestTextConfig.hpp"
#include "src/core/types/TestShape.hpp"
#include "src/world/scenes/TestShapeMaterials.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/render/scene/world/World.hpp"

class SceneLoaderCallback;
class SceneDocument;

namespace scene {

// One independently owned scene document: its CPU octrees/chunk state, its
// persisted camera and the procedural type that produced it. SceneManager owns
// the tab list; only the active tab is ever bound to the renderer.
class SceneTab {
public:
    SceneTab(std::string typeId, std::string name,
             std::unique_ptr<World> world, const Camera& camera);
    ~SceneTab();

    SceneTab(const SceneTab&) = delete;
    SceneTab& operator=(const SceneTab&) = delete;

    World& world() { return *world_; }
    const World& world() const { return *world_; }

    Camera& camera() { return camera_; }
    const Camera& camera() const { return camera_; }

    // Camera pose captured when this tab's scene content was first framed
    // (the loader's camera pose, or the camera at tab creation for file/empty
    // tabs). The camera widget's Reset Camera restores it.
    const Camera& initialCamera() const { return initialCamera_; }
    void setInitialCamera(const Camera& camera) { initialCamera_ = camera; }

    const std::string& typeId() const { return typeId_; }
    void setTypeId(std::string typeId) { typeId_ = std::move(typeId); }

    const std::string& name() const { return name_; }
    void setName(std::string name) { name_ = std::move(name); }

    TestShape testShape() const { return testShape_; }
    void setTestShape(TestShape shape) { testShape_ = shape; }

    const tree::TreeParameters& treeParams() const { return treeParams_; }
    void setTreeParams(const tree::TreeParameters& params) { treeParams_ = params; }

    const TestTextConfig& testTextConfig() const { return testTextConfig_; }
    void setTestTextConfig(const TestTextConfig& config) { testTextConfig_ = config; }

    const std::array<int, 2>& testMaterialBrushes() const {
        return testMaterialBrushes_;
    }

    const OpenWorldTerrainSettings& openWorldTerrain() const {
        return openWorldTerrain_;
    }
    void setOpenWorldTerrain(const OpenWorldTerrainSettings& settings) {
        openWorldTerrain_ = settings;
    }
    void setTestMaterialBrushes(const std::array<int, 2>& brushes) {
        testMaterialBrushes_ = brushes;
    }

    bool contentReady() const {
        return contentReady_.load(std::memory_order_acquire);
    }
    void setContentReady(bool ready) {
        contentReady_.store(ready, std::memory_order_release);
    }

    // File this tab was loaded from, empty for procedural tabs (a `.vkscene`
    // document load also records its source path).
    const std::string& sourcePath() const { return sourcePath_; }
    void setSourcePath(std::string path) { sourcePath_ = std::move(path); }

    // `.vkscene` document that defines this tab (the built-in type document
    // for procedural tabs, or the loaded file document). Null for legacy
    // binary `.scene` bundle loads.
    const std::shared_ptr<const SceneDocument>& document() const {
        return document_;
    }
    // Previous document when the tab switched documents (used by the host to
    // remove extra layers declared only by the outgoing recipe).
    const std::shared_ptr<const SceneDocument>& previousDocument() const {
        return previousDocument_;
    }
    void setDocument(std::shared_ptr<const SceneDocument> document) {
        if (document_ && document_.get() != document.get()) {
            previousDocument_ = document_;
        }
        document_ = std::move(document);
    }

    // Procedural loaders can own live event listeners that outlive the content
    // build (e.g. the Main scene's infinite-terrain camera listener). The tab
    // keeps the loader alive so that handler stays valid while the tab exists.
    // File/empty tabs have no loader.
    SceneLoaderCallback* loader() const { return loader_.get(); }
    void setLoader(std::unique_ptr<SceneLoaderCallback> loader);

private:
    std::string typeId_;
    std::string name_;
    std::string sourcePath_;
    std::unique_ptr<World> world_;
    Camera camera_;
    Camera initialCamera_;
    TestShape testShape_ = TestShape::Cube;
    tree::TreeParameters treeParams_;
    TestTextConfig testTextConfig_;
    std::array<int, 2> testMaterialBrushes_{
        kNoTestMaterialOverride, kNoTestMaterialOverride};
    OpenWorldTerrainSettings openWorldTerrain_;
    std::shared_ptr<const SceneDocument> document_;
    std::shared_ptr<const SceneDocument> previousDocument_;
    std::unique_ptr<SceneLoaderCallback> loader_;
    std::atomic<bool> contentReady_{false};
};

} // namespace scene
