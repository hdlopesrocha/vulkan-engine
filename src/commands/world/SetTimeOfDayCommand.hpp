#pragma once

#include "src/core/commands/Command.hpp"
#include "src/world/weather/WeatherTimeOfDay.hpp"

class SetTimeOfDayCommand : public Command {
public:
    SetTimeOfDayCommand(weather::TimeOfDay timeOfDay_) : timeOfDay(timeOfDay_) {}
    const char* name() const override { return "SetTimeOfDayCommand"; }

    weather::TimeOfDay timeOfDay;
};
