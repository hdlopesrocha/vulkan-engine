#pragma once

#include "src/core/events/Event.hpp"

// Event: request the src/app/window to close
class CloseWindowEvent : public Event {
public:
    CloseWindowEvent() = default;
};