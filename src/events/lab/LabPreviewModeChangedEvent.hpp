#pragma once

#include "src/core/events/Event.hpp"

class LabPreviewModeChangedEvent : public Event {
public:
    LabPreviewModeChangedEvent(int mode_) : mode(mode_) {}

    int mode;
};
