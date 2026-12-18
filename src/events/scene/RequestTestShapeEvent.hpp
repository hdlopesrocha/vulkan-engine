#pragma once

#include "src/core/events/Event.hpp"
#include <array>
#include "src/core/types/TestShape.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/core/types/TestTextConfig.hpp"

class RequestTestShapeEvent : public Event {
public:
    RequestTestShapeEvent(TestShape shape_, tree::TreeParameters treeParams_, TestTextConfig testText_, std::array<int, 2> materialBrushes_) : shape(shape_), treeParams(treeParams_), testText(testText_), materialBrushes(materialBrushes_) {}

    TestShape shape;
    tree::TreeParameters treeParams;
    TestTextConfig testText;
    std::array<int, 2> materialBrushes;
};
