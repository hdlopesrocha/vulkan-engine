#pragma once

#include "src/core/events/Event.hpp"

class UndoBrushEvent : public Event {
public:
    UndoBrushEvent(int layer_, bool group_) : layer(layer_), group(group_) {}

    int layer;
    bool group;
};
