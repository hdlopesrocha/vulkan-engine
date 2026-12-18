#pragma once

#include "src/core/events/Event.hpp"
#include <string>
#include "src/world/layers/LayerRendererType.hpp"

class LayerAddedEvent : public Event {
public:
    LayerAddedEvent(std::string layerName_, LayerRendererType renderer_) : layerName(layerName_), renderer(renderer_) {}

    std::string layerName;
    LayerRendererType renderer;
};
