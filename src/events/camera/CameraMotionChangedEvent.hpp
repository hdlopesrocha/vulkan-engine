#pragma once

#include "src/core/events/Event.hpp"

class CameraMotionChangedEvent : public Event {
public:
    CameraMotionChangedEvent(float moveSpeed_, float angularSpeedRad_) : moveSpeed(moveSpeed_), angularSpeedRad(angularSpeedRad_) {}

    float moveSpeed;
    float angularSpeedRad;
};
