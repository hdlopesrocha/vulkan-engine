#pragma once

#include "src/core/events/Event.hpp"

class LayerRepopulationRequestedEvent : public Event {
public:
    LayerRepopulationRequestedEvent(int layerId_) : layerId(layerId_) {}

    int layerId;
};
