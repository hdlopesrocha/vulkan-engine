#pragma once

#include "src/core/events/Event.hpp"

class AmbientOcclusionChangedEvent : public Event {
public:
    AmbientOcclusionChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
