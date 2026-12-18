#pragma once

#include "src/core/events/Event.hpp"

class WeatherEnabledChangedEvent : public Event {
public:
    WeatherEnabledChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
