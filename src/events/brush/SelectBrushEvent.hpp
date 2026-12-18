#pragma once

#include "src/core/events/Event.hpp"

class SelectBrushEvent : public Event {
public:
    SelectBrushEvent(int index_) : index(index_) {}

    int index;
};
