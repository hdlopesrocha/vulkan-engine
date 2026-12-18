#pragma once

#include "src/core/commands/Command.hpp"
#include <string>

class LoadSceneFileCommand : public Command {
public:
    LoadSceneFileCommand(std::string path_) : path(path_) {}
    const char* name() const override { return "LoadSceneFileCommand"; }

    std::string path;
};
