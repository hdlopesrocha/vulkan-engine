#pragma once

#include "src/core/events/Event.hpp"

class DropletsChangedEvent : public Event {
public:
    DropletsChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
