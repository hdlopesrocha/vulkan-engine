#pragma once

#include "src/core/commands/Command.hpp"
#include <array>
#include "src/core/types/TestShape.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/core/types/TestTextConfig.hpp"

class RequestTestShapeCommand : public Command {
public:
    RequestTestShapeCommand(TestShape shape_, tree::TreeParameters treeParams_, TestTextConfig testText_, std::array<int, 2> materialBrushes_) : shape(shape_), treeParams(treeParams_), testText(testText_), materialBrushes(materialBrushes_) {}
    const char* name() const override { return "RequestTestShapeCommand"; }

    TestShape shape;
    tree::TreeParameters treeParams;
    TestTextConfig testText;
    std::array<int, 2> materialBrushes;
};
