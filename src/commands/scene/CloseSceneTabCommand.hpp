#pragma once

#include "src/core/commands/Command.hpp"
#include <cstddef>

class CloseSceneTabCommand : public Command {
public:
    CloseSceneTabCommand(size_t index_) : index(index_) {}
    const char* name() const override { return "CloseSceneTabCommand"; }

    size_t index;
};
