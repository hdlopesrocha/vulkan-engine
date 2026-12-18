#pragma once

#include "src/core/commands/Command.hpp"

class ResetSettingsCommand : public Command {
public:
    ResetSettingsCommand() = default;
    const char* name() const override { return "ResetSettingsCommand"; }

};
