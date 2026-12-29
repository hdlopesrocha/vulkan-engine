#pragma once

#include <string>

struct WildlifeCheckpoint {
    std::string name;
    double timeYears = 0.0;
    int step = 0;
    std::string serializedState;
};
