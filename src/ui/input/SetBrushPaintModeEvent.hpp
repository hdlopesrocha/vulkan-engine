#pragma once

#include "src/core/events/Event.hpp"
#include "src/ui/input/Brush3dManager.hpp"

class SetBrushPaintModeEvent : public Event {
public:
    explicit SetBrushPaintModeEvent(BrushPaintMode mode_) : mode(mode_) {}

    BrushPaintMode mode;
};
