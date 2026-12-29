#pragma once

#include <cstddef>
#include <string>

#include "src/world/geotime/GeologicalState.hpp"

// Named or automatic timeline snapshot used for pause/resume, checkpoint
// restore and age navigation. Automatic checkpoints are bounded; intermediate
// time steps are never all retained.
struct GeologicalCheckpoint {
    std::string name;
    double elapsedTimeYears = 0.0;
    double ageMa = 0.0;
    std::size_t nextEventIndex = 0u;
    bool automatic = false;
    GeologicalState state;
};
