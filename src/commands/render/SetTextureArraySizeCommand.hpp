#pragma once

#include "src/core/commands/Command.hpp"
#include <cstdint>

class SetTextureArraySizeCommand : public Command {
public:
    SetTextureArraySizeCommand(uint32_t size_) : size(size_) {}
    const char* name() const override { return "SetTextureArraySizeCommand"; }

    uint32_t size;
};
