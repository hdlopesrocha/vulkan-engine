#pragma once

#include "src/core/events/Event.hpp"
#include "src/ui/input/Brush3dManager.hpp"

// Event to set the active brush control mode across all controller contexts.
class SetBrushControlEvent : public Event {
public:
    explicit SetBrushControlEvent(BrushControlMode mode_) : mode(mode_) {}

    BrushControlMode mode;
};
