#pragma once

class SceneRenderer;
class Settings;
class World;

namespace scene {

// Keeps the debug SDF-cube / bounding-box overlays in sync with their settings.
// Toggle-on performs the one-shot collection of every live chunk; the steady
// state is a couple of enabled-bit checks.
class SceneDebugOverlayController {
public:
    // `contentLoading` suppresses the octree walk while the content worker owns
    // the trees.
    void update(World& world, SceneRenderer& renderer, Settings& settings,
                bool contentLoading);

private:
    void recollect(World& world, SceneRenderer& renderer);
};

} // namespace scene
