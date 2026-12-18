#include "src/app/controllers/BenchCameraController.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

#include "src/core/math/Camera.hpp"

namespace app {

void BenchCameraController::configureFromEnvironment(const Camera& startCamera) {
    const char* path = std::getenv("VULKAN_CAMERA_PATH");
    if (path == nullptr) return;

    const std::string value(path);
    if (value == "static") path_ = Path::Static;
    else if (value == "pan5") path_ = Path::Pan5;
    else if (value == "pan60") path_ = Path::Pan60;
    else if (value == "dolly") path_ = Path::Dolly;
    else if (value == "strafe") path_ = Path::Strafe;
    else if (!value.empty()) {
        std::cerr << "[BenchCamera] unknown VULKAN_CAMERA_PATH '" << value
                  << "'; expected static|pan5|pan60|dolly|strafe" << std::endl;
    }

    if (path_ == Path::None) return;
    basePosition_ = startCamera.getPosition();
    baseOrientation_ = startCamera.getOrientation();
    frame_ = 0;
    std::cout << "[BenchCamera] deterministic path '" << value << "' from ("
              << basePosition_.x << ", " << basePosition_.y << ", "
              << basePosition_.z << ")" << std::endl;
}

void BenchCameraController::rebaseIfActive(const Camera& camera) {
    if (path_ == Path::None) return;
    basePosition_ = camera.getPosition();
    baseOrientation_ = camera.getOrientation();
    frame_ = 0;
}

void BenchCameraController::update(Camera& camera, bool frozen) {
    if (path_ == Path::None) return;

    if (frozen) {
        camera.setPose(basePosition_, baseOrientation_);
        return;
    }

    if (path_ == Path::Static) {
        camera.setPose(basePosition_, baseOrientation_);
        return;
    }

    // The path is defined at the nominal 60 fps benchmark cadence: one step
    // per update, not per wall-clock second.
    const float frame = static_cast<float>(frame_++);
    glm::vec3 position = basePosition_;
    glm::quat orientation = baseOrientation_;
    const glm::vec3 forward =
        glm::normalize(glm::rotate(baseOrientation_, glm::vec3(0.0f, 0.0f, -1.0f)));
    const glm::vec3 right =
        glm::normalize(glm::rotate(baseOrientation_, glm::vec3(1.0f, 0.0f, 0.0f)));

    switch (path_) {
        case Path::Pan5:
        case Path::Pan60: {
            const float rate = (path_ == Path::Pan5) ? 5.0f : 60.0f;
            const float yaw = glm::radians(rate) * (frame / 60.0f);
            orientation = glm::normalize(
                glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)) *
                baseOrientation_);
            break;
        }
        case Path::Dolly:
            position += forward * frame; // 1 m/frame
            break;
        case Path::Strafe:
            position += right * (0.5f * frame); // 0.5 m/frame
            break;
        case Path::Static:
        case Path::None:
            break;
    }
    camera.setPose(position, orientation);
}

} // namespace app
