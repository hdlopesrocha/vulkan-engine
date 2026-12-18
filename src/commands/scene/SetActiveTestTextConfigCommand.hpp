#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/types/TestTextConfig.hpp"

class SetActiveTestTextConfigCommand : public Command {
public:
    SetActiveTestTextConfigCommand(TestTextConfig config_) : config(config_) {}
    const char* name() const override { return "SetActiveTestTextConfigCommand"; }

    TestTextConfig config;
};
