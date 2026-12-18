#pragma once

#include "src/core/events/Event.hpp"
#include <string>

class LayerRenamedEvent : public Event {
public:
    LayerRenamedEvent(int layerId_, std::string layerName_) : layerId(layerId_), layerName(layerName_) {}

    int layerId;
    std::string layerName;
};
