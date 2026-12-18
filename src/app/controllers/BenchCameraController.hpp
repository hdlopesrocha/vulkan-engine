#pragma once

#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

class Camera;

namespace app {

// Deterministic benchmark camera paths (VULKAN_CAMERA_PATH). Kept out of
// MyApp so the frame code only asks the controller to apply the current pose.
class BenchCameraController {
public:
    enum class Path { None, Static, Pan5, Pan60, Dolly, Strafe };

    // Parses VULKAN_CAMERA_PATH and captures the start pose. Unknown values are
    // reported and leave the controller inactive.
    void configureFromEnvironment(const Camera& startCamera);

    // Advances the path by one update and applies it to `camera`. While
    // `frozen` is true (content still building) the start pose is held and the
    // frame counter does not advance, so A/B runs align on the ready period.
    void update(Camera& camera, bool frozen = false);

    // Re-anchors an active path to a newly loaded scene's camera pose.
    void rebaseIfActive(const Camera& camera);

    bool active() const { return path_ != Path::None; }
    Path path() const { return path_; }

private:
    Path path_ = Path::None;
    glm::vec3 basePosition_{0.0f};
    glm::quat baseOrientation_{1.0f, 0.0f, 0.0f, 0.0f};
    uint64_t frame_ = 0;
};

} // namespace app
