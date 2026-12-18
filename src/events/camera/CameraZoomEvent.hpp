#pragma once

#include "src/core/events/Event.hpp"

class CameraZoomEvent : public Event {
public:
    CameraZoomEvent(float factor_) : factor(factor_) {}

    float factor;
};
