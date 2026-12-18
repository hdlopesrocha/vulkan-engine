#pragma once

#include "src/core/commands/Command.hpp"
#include <cstdint>

class RemoveLabEntryCommand : public Command {
public:
    RemoveLabEntryCommand(uint32_t index_) : index(index_) {}
    const char* name() const override { return "RemoveLabEntryCommand"; }

    uint32_t index;
};
