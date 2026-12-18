#pragma once

#include "src/core/events/Event.hpp"

class ShadowsChangedEvent : public Event {
public:
    ShadowsChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
