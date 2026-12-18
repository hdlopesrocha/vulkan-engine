#pragma once

#include "src/core/commands/Command.hpp"
#include <cstddef>

class SwitchSceneTabCommand : public Command {
public:
    SwitchSceneTabCommand(size_t index_) : index(index_) {}
    const char* name() const override { return "SwitchSceneTabCommand"; }

    size_t index;
};
