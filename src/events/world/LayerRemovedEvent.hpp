#pragma once

#include "src/core/events/Event.hpp"

class LayerRemovedEvent : public Event {
public:
    LayerRemovedEvent(int layerId_) : layerId(layerId_) {}

    int layerId;
};
