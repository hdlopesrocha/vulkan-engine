#pragma once

#include "src/core/events/Event.hpp"

class LayerVisibilityChangedEvent : public Event {
public:
    LayerVisibilityChangedEvent(int layerId_, bool renderEnabled_, bool impostorEnabled_) : layerId(layerId_), renderEnabled(renderEnabled_), impostorEnabled(impostorEnabled_) {}

    int layerId;
    bool renderEnabled;
    bool impostorEnabled;
};
