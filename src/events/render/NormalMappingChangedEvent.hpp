#pragma once

#include "src/core/events/Event.hpp"

class NormalMappingChangedEvent : public Event {
public:
    NormalMappingChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
