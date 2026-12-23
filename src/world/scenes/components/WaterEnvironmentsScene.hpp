#pragma once

#include "src/world/scenes/SceneCameraPose.hpp"

class SceneDocument;

// Camera-view helper for the built-in `water-environments` validation scene.
// The scene document authors a `sceneConfiguration.views` array (nine
// environments with camera position/yaw/pitch/roll and a suggested water
// profile); VULKAN_WATER_ENV_VIEW selects the active view. Geometry itself is
// authored as generic document objects and needs no custom loader.
class WaterEnvironmentsScene {
public:
    static constexpr const char* kSceneKind = "water-environments";
    static constexpr int kViewCount = 9;

    // Returns the selected authored view pose, or an invalid pose when the
    // document has no views. `VULKAN_WATER_ENV_VIEW` (0..N-1 or view name)
    // overrides the default view 0.
    static SceneCameraPose cameraPose(const SceneDocument& document);
};
