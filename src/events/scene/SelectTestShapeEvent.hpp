#pragma once

#include "src/core/events/Event.hpp"
#include "src/core/types/TestShape.hpp"

class SelectTestShapeEvent : public Event {
public:
    SelectTestShapeEvent(TestShape shape_) : shape(shape_) {}

    TestShape shape;
};
