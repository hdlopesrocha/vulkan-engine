#pragma once

#include "src/core/commands/Command.hpp"
#include <string>
#include "src/world/scenes/LoadOptions.hpp"

class OpenSceneTabCommand : public Command {
public:
    OpenSceneTabCommand(std::string typeId_, scene::LoadOptions options_, bool generate_) : typeId(typeId_), options(options_), generate(generate_) {}
    const char* name() const override { return "OpenSceneTabCommand"; }

    std::string typeId;
    scene::LoadOptions options;
    bool generate;
};
