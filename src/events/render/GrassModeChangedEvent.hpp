#pragma once

#include "src/core/events/Event.hpp"
#include "src/core/settings/Settings.hpp"

class GrassModeChangedEvent : public Event {
public:
    GrassModeChangedEvent(Settings::GrassMode mode_) : mode(mode_) {}

    Settings::GrassMode mode;
};
