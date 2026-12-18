#pragma once

#include "src/core/events/Event.hpp"

class DiffuseGIChangedEvent : public Event {
public:
    DiffuseGIChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
