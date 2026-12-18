#pragma once

#include "src/core/commands/Command.hpp"
#include "src/world/weather/WeatherSeason.hpp"

class SetSeasonCommand : public Command {
public:
    SetSeasonCommand(weather::Season season_) : season(season_) {}
    const char* name() const override { return "SetSeasonCommand"; }

    weather::Season season;
};
