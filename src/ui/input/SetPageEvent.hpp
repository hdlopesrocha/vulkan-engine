#pragma once

#include "src/core/events/Event.hpp"
#include "src/ui/input/ControllerContext.hpp"
#include "src/ui/input/Brush3dManager.hpp"

class SetPageEvent : public Event {
public:
    SetPageEvent(PageCategory category_, PageControl control_,
                 BrushControlMode brushMode_ = BrushControlMode::TRANSLATE)
        : category(category_), control(control_), brushMode(brushMode_) {}

    PageCategory category;
    PageControl control;
    BrushControlMode brushMode;
};
