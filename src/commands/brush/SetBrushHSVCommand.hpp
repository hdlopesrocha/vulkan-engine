#pragma once

#include "src/core/commands/Command.hpp"
#include <string>

class SetBrushHSVCommand : public Command {
public:
    SetBrushHSVCommand(std::string component_, float value_) : component(component_), value(value_) {}
    const char* name() const override { return "SetBrushHSVCommand"; }

    std::string component;
    float value;
};
