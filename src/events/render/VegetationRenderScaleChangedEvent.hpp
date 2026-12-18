#pragma once

#include "src/core/events/Event.hpp"

class VegetationRenderScaleChangedEvent : public Event {
public:
    VegetationRenderScaleChangedEvent(float scale_) : scale(scale_) {}

    float scale;
};
