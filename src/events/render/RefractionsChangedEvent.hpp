#pragma once

#include "src/core/events/Event.hpp"

class RefractionsChangedEvent : public Event {
public:
    RefractionsChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
