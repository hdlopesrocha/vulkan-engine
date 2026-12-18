#pragma once

#include "src/core/events/Event.hpp"

class CameraOrbitEvent : public Event {
public:
    CameraOrbitEvent(float yawDeltaDeg_, float pitchDeltaDeg_) : yawDeltaDeg(yawDeltaDeg_), pitchDeltaDeg(pitchDeltaDeg_) {}

    float yawDeltaDeg;
    float pitchDeltaDeg;
};
