#pragma once

#include "src/core/commands/Command.hpp"

class SetLabPreviewModeCommand : public Command {
public:
    SetLabPreviewModeCommand(int mode_) : mode(mode_) {}
    const char* name() const override { return "SetLabPreviewModeCommand"; }

    int mode;
};
