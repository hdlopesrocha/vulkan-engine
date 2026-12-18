#pragma once

#include "src/core/commands/Command.hpp"

class CancelBlenderExportCommand : public Command {
public:
    CancelBlenderExportCommand() = default;
    const char* name() const override { return "CancelBlenderExportCommand"; }

};
