#pragma once

#include "src/core/events/Event.hpp"
#include "src/ui/input/Brush3dManager.hpp"

class SetBrushDragModeEvent : public Event {
public:
    explicit SetBrushDragModeEvent(BrushDragMode mode_) : mode(mode_) {}

    BrushDragMode mode;
};
