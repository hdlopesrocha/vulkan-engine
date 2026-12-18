#pragma once

#include "src/core/events/Event.hpp"

class DisplacementChangedEvent : public Event {
public:
    DisplacementChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
