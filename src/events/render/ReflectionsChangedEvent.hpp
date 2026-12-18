#pragma once

#include "src/core/events/Event.hpp"

class ReflectionsChangedEvent : public Event {
public:
    ReflectionsChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
