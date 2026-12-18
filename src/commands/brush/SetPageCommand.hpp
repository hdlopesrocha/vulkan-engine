#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/types/PageCategory.hpp"
#include "src/core/types/PageControl.hpp"
#include "src/core/types/BrushControlMode.hpp"

class SetPageCommand : public Command {
public:
    SetPageCommand(PageCategory category_, PageControl control_, BrushControlMode brushMode_) : category(category_), control(control_), brushMode(brushMode_) {}
    const char* name() const override { return "SetPageCommand"; }

    PageCategory category;
    PageControl control;
    BrushControlMode brushMode;
};
