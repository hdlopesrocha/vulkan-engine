#pragma once

#include "src/world/weather/SolarPosition.hpp"
#include "src/world/weather/document/WeatherAstronomyConfig.hpp"

// Continuous solar position, sunrise/sunset, twilight and polar-day/night
// calculations. The simulated day always has 24 simulated hours; only the
// illuminated portion varies with latitude, date, declination and hemisphere.
class SolarCalculator {
public:
    static SolarPosition compute(int year, int month, int day, double hour,
                                 const WeatherAstronomyConfig& config);
    static double dayOfYear(int year, int month, int day, double hour = 0.0);
    static double solarDeclinationDeg(double dayOfYear);
    static double equationOfTimeMinutes(double dayOfYear);
};
