#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/types/TestShape.hpp"

class SelectTestShapeCommand : public Command {
public:
    SelectTestShapeCommand(TestShape shape_) : shape(shape_) {}
    const char* name() const override { return "SelectTestShapeCommand"; }

    TestShape shape;
};
