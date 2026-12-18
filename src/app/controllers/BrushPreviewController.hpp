#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/sdf/composition/CompiledCompositeBrush.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"

class Brush3dManager;
class SceneRenderer;
class VulkanApp;

namespace app {

// Streams the selected brush (single primitive or compiled composite) into the
// preview renderer's per-frame UBO/storage buffers. Revision-gated: the linear
// GPU program is recompiled only when the CPU composition changed.
class BrushPreviewController {
public:
    BrushPreviewController() = default;
    void configure(VulkanApp* app, SceneRenderer* renderer, Brush3dManager& manager,
                   glm::vec3& cachedSweepStart, glm::vec3& cachedTargetSweepStart) {
        app_ = app;
        renderer_ = renderer;
        manager_ = &manager;
        sweepStart_ = &cachedSweepStart;
        targetSweepStart_ = &cachedTargetSweepStart;
    }
    void update(uint32_t frameIndex);

private:
    uint32_t width() const;
    uint32_t height() const;

    VulkanApp* app_ = nullptr;
    SceneRenderer* renderer_ = nullptr;
    Brush3dManager* manager_ = nullptr;
    glm::vec3* sweepStart_ = nullptr;
    glm::vec3* targetSweepStart_ = nullptr;
    CompiledCompositeBrush cachedComposite_;
};

} // namespace app
