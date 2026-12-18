#pragma once

#include "src/core/events/Event.hpp"

class WindParticlesChangedEvent : public Event {
public:
    WindParticlesChangedEvent(bool enabled_) : enabled(enabled_) {}

    bool enabled;
};
