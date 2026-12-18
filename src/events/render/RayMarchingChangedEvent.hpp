#pragma once

#include "src/core/events/Event.hpp"

class RayMarchingChangedEvent : public Event {
public:
    RayMarchingChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
