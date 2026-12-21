#pragma once

#include <memory>
#include <string>

#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"

class SceneLoaderCallback;

// Maps a `.vkscene` sceneType (builder id) to the procedural loader that
// constructs its CPU geometry. Presentation metadata, camera, lights, layers
// and configuration live in the scene document; this factory only owns the
// imperative geometry builders that consume that configuration.
class SceneLoaderFactory {
public:
    static bool isKnownType(const std::string& sceneType);
    static std::unique_ptr<SceneLoaderCallback> create(
        const std::string& sceneType, const scene::LoadOptions& options);
    // True for scene types whose framing camera depends on runtime options,
    // environment overrides or viewer state (Test shape, labs, realism/SDF
    // debug views, visibility water continuation).
    static bool hasDynamicCamera(const std::string& sceneType);
};
