#include "src/core/math/Camera.hpp"
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include "src/core/events/TranslateCameraEvent.hpp"
#include "src/core/events/RotateCameraEvent.hpp"

Camera::Camera(const glm::vec3 &pos, const glm::quat &orient)
    : position(pos), orientation(orient), projection(glm::mat4(1.0f)) {};

// Camera input is now event-driven. Keyboard handling is performed by a separate
// KeyboardPublisher which converts key state into camera/window events and
// publishes them to the EventManager.

glm::mat4 Camera::getViewMatrix() const {
    // Build the look-at basis directly from the stored orientation instead of
    // calling glm::lookAt(position, position + f, u). At planetary coordinates
    // (millions of metres, e.g. planet-fixed Earth/Moon scenes) `position + f`
    // quantizes the forward vector to the world-position float ULP, rotating
    // the view matrix by tens of degrees. The explicit basis keeps the rotation
    // exact and only rounds the translation dot products.
    const glm::vec3 f = getForward();
    const glm::vec3 u = getUp();
    glm::vec3 s = glm::cross(f, u);
    const float sLen = glm::length(s);
    if (!std::isfinite(sLen) || sLen < 1.0e-6f) {
        const glm::vec3 fallback = std::fabs(f.y) < 0.9f
            ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
        s = glm::cross(f, fallback);
    }
    s = glm::normalize(s);
    const glm::vec3 up = glm::cross(s, f);
    glm::mat4 view(1.0f);
    view[0][0] = s.x;  view[1][0] = s.y;  view[2][0] = s.z;
    view[0][1] = up.x; view[1][1] = up.y; view[2][1] = up.z;
    view[0][2] = -f.x; view[1][2] = -f.y; view[2][2] = -f.z;
    view[3][0] = -glm::dot(s, position);
    view[3][1] = -glm::dot(up, position);
    view[3][2] = glm::dot(f, position);
    return view;
}

glm::mat4 Camera::getViewProjectionMatrix() const {
    return projection * getViewMatrix();
}

void Camera::setProjection(const glm::mat4 &proj) {
    projection = proj;
}

void Camera::setPose(const glm::vec3 &pos, const glm::quat &orient) {
    position = pos;
    orientation = glm::normalize(orient);
}

void Camera::rotateEuler(float yawDeg, float pitchDeg, float rollDeg) {
    // Convert degrees to radians and apply yaw (around world up), pitch (around right), roll (around forward)
    float yaw = glm::radians(yawDeg);
    float pitch = glm::radians(pitchDeg);
    float roll = glm::radians(rollDeg);

    // Apply yaw around world up (0,1,0)
    orientation = glm::normalize(glm::angleAxis(yaw, glm::vec3(0.0f,1.0f,0.0f)) * orientation);

    // Apply pitch around camera right
    glm::vec3 right = getRight();
    orientation = glm::normalize(glm::angleAxis(pitch, right) * orientation);

    // Apply roll around camera forward
    glm::vec3 forward = getForward();
    orientation = glm::normalize(glm::angleAxis(roll, forward) * orientation);
}

void Camera::onEvent(const EventPtr &event) {
    if (!event) return;
    // Translate
    if (auto t = std::dynamic_pointer_cast<TranslateCameraEvent>(event)) {
        translate(t->delta);
        return;
    }
    // Rotate
    if (auto r = std::dynamic_pointer_cast<RotateCameraEvent>(event)) {
        rotateEuler(r->yaw, r->pitch, r->roll);
        return;
    }
}

// Moved from header: immediate translation
void Camera::translate(const glm::vec3 &d) {
    position += d;
}

float Camera::getFovYDegrees() const {
    // glm::perspective puts 1/tan(fovY/2) in [1][1].
    const float m11 = projection[1][1];
    if (!(m11 > 1e-6f)) return 60.0f;
    return glm::degrees(2.0f * std::atan(1.0f / m11));
}
