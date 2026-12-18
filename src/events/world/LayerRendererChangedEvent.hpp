#pragma once

#include "src/core/events/Event.hpp"
#include "src/world/layers/LayerRendererType.hpp"

class LayerRendererChangedEvent : public Event {
public:
    LayerRendererChangedEvent(int layerId_, LayerRendererType renderer_) : layerId(layerId_), renderer(renderer_) {}

    int layerId;
    LayerRendererType renderer;
};
