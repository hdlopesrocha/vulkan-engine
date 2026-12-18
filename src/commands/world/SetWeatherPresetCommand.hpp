#pragma once

#include "src/core/commands/Command.hpp"
#include "src/world/weather/WeatherPreset.hpp"

class SetWeatherPresetCommand : public Command {
public:
    SetWeatherPresetCommand(weather::Preset preset_) : preset(preset_) {}
    const char* name() const override { return "SetWeatherPresetCommand"; }

    weather::Preset preset;
};
