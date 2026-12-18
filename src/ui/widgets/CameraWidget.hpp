#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/core/math/Camera.hpp"
#include <functional>

#include <imgui.h>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/euler_angles.hpp>

class CameraWidget : public Widget {
public:
    // The reset callback restores the active scene's initial camera pose
    // (SceneManager owns that pose; the widget only forwards the click).
    using ResetCameraCallback = std::function<void()>;

    CameraWidget(Camera* cam, ResetCameraCallback callback = {});
    
    void render() override;

private:
    Camera* camera;
    ResetCameraCallback resetCameraCallback;
};
