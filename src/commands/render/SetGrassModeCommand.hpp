#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/settings/Settings.hpp"

class SetGrassModeCommand : public Command {
public:
    SetGrassModeCommand(Settings::GrassMode mode_) : mode(mode_) {}
    const char* name() const override { return "SetGrassModeCommand"; }

    Settings::GrassMode mode;
};
