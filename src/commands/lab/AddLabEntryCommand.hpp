#pragma once

#include "src/core/commands/Command.hpp"
#include <cstdint>

class AddLabEntryCommand : public Command {
public:
    AddLabEntryCommand(uint32_t baseMaterial_) : baseMaterial(baseMaterial_) {}
    const char* name() const override { return "AddLabEntryCommand"; }

    uint32_t baseMaterial;
};
