#pragma once

#include "src/core/commands/Command.hpp"
#include <array>

class SetTestMaterialBrushesCommand : public Command {
public:
    SetTestMaterialBrushesCommand(std::array<int, 2> brushes_) : brushes(brushes_) {}
    const char* name() const override { return "SetTestMaterialBrushesCommand"; }

    std::array<int, 2> brushes;
};
