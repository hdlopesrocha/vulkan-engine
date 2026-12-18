#pragma once

#include "src/core/commands/Command.hpp"
#include <string>

class StartBlenderExportCommand : public Command {
public:
    StartBlenderExportCommand(std::string path_) : path(path_) {}
    const char* name() const override { return "StartBlenderExportCommand"; }

    std::string path;
};
