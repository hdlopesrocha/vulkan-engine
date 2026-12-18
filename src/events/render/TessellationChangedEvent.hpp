#pragma once

#include "src/core/events/Event.hpp"

class TessellationChangedEvent : public Event {
public:
    TessellationChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
