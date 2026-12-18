#pragma once

#include "src/core/commands/Command.hpp"
#include <string>

class SetLightAngleCommand : public Command {
public:
    SetLightAngleCommand(std::string component_, float value_) : component(component_), value(value_) {}
    const char* name() const override { return "SetLightAngleCommand"; }

    std::string component;
    float value;
};
