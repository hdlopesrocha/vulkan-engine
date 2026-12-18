#pragma once

#include "src/core/commands/Command.hpp"
#include <string>
#include "src/world/scenes/LoadOptions.hpp"

class GenerateSceneCommand : public Command {
public:
    GenerateSceneCommand(std::string typeId_, scene::LoadOptions options_) : typeId(typeId_), options(options_) {}
    const char* name() const override { return "GenerateSceneCommand"; }

    std::string typeId;
    scene::LoadOptions options;
};
