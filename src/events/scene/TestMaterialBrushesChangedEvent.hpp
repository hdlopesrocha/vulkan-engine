#pragma once

#include "src/core/events/Event.hpp"
#include <array>

class TestMaterialBrushesChangedEvent : public Event {
public:
    TestMaterialBrushesChangedEvent(std::array<int, 2> brushes_) : brushes(brushes_) {}

    std::array<int, 2> brushes;
};
