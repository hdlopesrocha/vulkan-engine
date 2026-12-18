#pragma once

#include "src/core/commands/Command.hpp"

class CloseWindowCommand : public Command {
public:
    CloseWindowCommand() = default;
    const char* name() const override { return "CloseWindowCommand"; }

};
