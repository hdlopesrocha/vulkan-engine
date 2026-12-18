#pragma once
#include "src/core/events/Event.hpp"
#include <glm/glm.hpp>

// Event: the camera's world position changed.
//
// Published by the application after every path that can move the camera
// (input events, bench paths, agent commands), so camera-following systems do
// not need to poll or to know which input moved it. Rotation-only changes do
// not publish this event; consumers that need the view direction read the
// Camera directly.
class CameraMovedEvent : public Event {
public:
    CameraMovedEvent() = default;
    explicit CameraMovedEvent(const glm::vec3 &p) : position(p) {}

    glm::vec3 position{0.0f};
};
