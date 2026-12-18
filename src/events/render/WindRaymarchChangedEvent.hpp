#pragma once

#include "src/core/events/Event.hpp"

class WindRaymarchChangedEvent : public Event {
public:
    WindRaymarchChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
