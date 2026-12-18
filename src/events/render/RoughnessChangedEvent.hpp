#pragma once

#include "src/core/events/Event.hpp"

class RoughnessChangedEvent : public Event {
public:
    RoughnessChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
