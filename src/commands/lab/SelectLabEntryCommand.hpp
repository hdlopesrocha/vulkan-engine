#pragma once

#include "src/core/commands/Command.hpp"
#include <cstdint>

class SelectLabEntryCommand : public Command {
public:
    SelectLabEntryCommand(uint32_t index_) : index(index_) {}
    const char* name() const override { return "SelectLabEntryCommand"; }

    uint32_t index;
};
