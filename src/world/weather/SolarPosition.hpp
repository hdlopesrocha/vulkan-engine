#pragma once

// Result of the continuous astronomical solar calculation for one simulated
// date/time/location. All times are simulated local clock hours in [0,24).
struct SolarPosition {
    double sunElevationDeg = 0.0;
    double sunAzimuthDeg = 180.0;
    double sunriseHour = 6.0;
    double sunsetHour = 18.0;
    double daylightHours = 12.0;
    double civilDawnHour = 5.0;
    double civilDuskHour = 19.0;
    double nauticalDawnHour = 4.0;
    double nauticalDuskHour = 20.0;
    double astronomicalDawnHour = 3.0;
    double astronomicalDuskHour = 21.0;
    bool polarDay = false;
    bool polarNight = false;
    bool isDay = false;
    double darkness01 = 0.0; // 0 = day, 1 = astronomical night
    const char* daylightPhase = "Night";
    double timeUntilSunriseMinutes = 0.0;
    double timeUntilSunsetMinutes = 0.0;
};
