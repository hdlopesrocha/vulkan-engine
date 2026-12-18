#pragma once

#include "src/core/events/Event.hpp"

class LayerSelectedEvent : public Event {
public:
    LayerSelectedEvent(int layerId_) : layerId(layerId_) {}

    int layerId;
};
