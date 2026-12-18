#pragma once

#include "src/core/events/Event.hpp"
#include "src/world/weather/WeatherTimeOfDay.hpp"

class TimeOfDayChangedEvent : public Event {
public:
    TimeOfDayChangedEvent(weather::TimeOfDay timeOfDay_) : timeOfDay(timeOfDay_) {}

    weather::TimeOfDay timeOfDay;
};
