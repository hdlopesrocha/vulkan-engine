#pragma once

#include <functional>
#include <memory>
#include <string>

#include <glm/glm.hpp>

#include "src/core/types/TestTextConfig.hpp"
#include "src/world/layers/Layer.hpp"

class Brush3dManager;
class BrushEntry;
class Camera;
class MaterialMixLibrary;
class SceneRenderer;
class SceneServer;
class Settings;
class World;

struct AgentRenderRequest;
struct AgentRenderResult;

namespace app { class BrushUndoHistory; }
namespace scene { class SceneManager; class SceneTypeRegistry; }
class AnimationEditorApi;

enum class TestShape : int;

namespace app {

// Borrowed state for the agent controller. MyApp owns every referenced object
// and supplies the callbacks for operations that stay on the render thread or
// belong to VulkanApp. The controller never names MyApp.
struct AgentContext {
    Camera& camera;
    World*& world;
    bool& useRemote;
    std::unique_ptr<scene::SceneManager>& sceneManager;
    SceneRenderer*& sceneRenderer;
    Brush3dManager& brushManager;
    BrushUndoHistory& brushUndo;
    MaterialMixLibrary& materialMixLibrary;
    Settings& settings;
    scene::SceneTypeRegistry& sceneTypes;
    TestShape& selectedTestShape;
    TestTextConfig& testTextConfig;
    bool& raymarchDirty;
    float& raymarchDirtyTime;

    std::function<bool()> contentLoading;
    std::function<void()> syncLayers;
    std::function<void()> markRaymarchWorldDirty;
    std::function<void()> refreshTreeImpostorAssets;
    std::function<void()> dispatchAllEvents;
    std::function<void(Layer::Id, bool)> undoBrushLayer;
    std::function<void(Layer::Id)> repopulateLayer;
    std::function<void(const BrushEntry&, const glm::vec3&, Layer::Id)> applyBrushEvent;
    std::function<bool(const AgentRenderRequest&, AgentRenderResult&, std::string&)> captureFrame;
    std::function<bool(const std::string&, std::string&)> applyVehicleScenario;
    std::function<void(int&, int&, bool&)> renderInfo;
    // Serializes the app-owned SurfaceEffectStore into the V8 scene bundle
    // before LocalScene::save().
    std::function<std::string()> surfaceEffectStoreDocument;
    // Thin Animation Graph Editor transport bridge (owned by MyApp).
    AnimationEditorApi* animationEditor = nullptr;
};

} // namespace app
