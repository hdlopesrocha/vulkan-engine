#pragma once

#include "src/core/events/Event.hpp"
#include "src/world/weather/WeatherSeason.hpp"

class SeasonChangedEvent : public Event {
public:
    SeasonChangedEvent(weather::Season season_) : season(season_) {}

    weather::Season season;
};
