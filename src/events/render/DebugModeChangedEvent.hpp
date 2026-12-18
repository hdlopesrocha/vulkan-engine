#pragma once

#include "src/core/events/Event.hpp"

class DebugModeChangedEvent : public Event {
public:
    DebugModeChangedEvent(int mode_) : mode(mode_) {}

    int mode;
};
