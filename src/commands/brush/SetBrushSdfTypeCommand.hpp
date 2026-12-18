#pragma once

#include "src/core/commands/Command.hpp"

class SetBrushSdfTypeCommand : public Command {
public:
    SetBrushSdfTypeCommand(int sdfType_) : sdfType(sdfType_) {}
    const char* name() const override { return "SetBrushSdfTypeCommand"; }

    int sdfType;
};
