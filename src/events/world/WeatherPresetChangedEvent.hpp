#pragma once

#include "src/core/events/Event.hpp"
#include "src/world/weather/WeatherPreset.hpp"

class WeatherPresetChangedEvent : public Event {
public:
    WeatherPresetChangedEvent(weather::Preset preset_) : preset(preset_) {}

    weather::Preset preset;
};
