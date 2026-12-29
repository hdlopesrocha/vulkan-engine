#pragma once

#include <string>

// Named bounded ecological checkpoint storing versioned serialized state.
struct EcologicalCheckpoint {
    std::string name;
    double timeYears = 0.0;
    int step = 0;
    std::string serializedState;
    bool automatic = false;
};
