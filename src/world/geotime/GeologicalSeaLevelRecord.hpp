#pragma once

#include <string>

// Historical sea level sample recorded during timeline evolution.
struct GeologicalSeaLevelRecord {
    double elapsedTimeYears = 0.0;
    double ageMa = 0.0;
    float seaLevelMeters = 0.0f;
    std::string sourceEventId;
};
