#pragma once

#include "src/core/events/Event.hpp"

class CloudsChangedEvent : public Event {
public:
    CloudsChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
