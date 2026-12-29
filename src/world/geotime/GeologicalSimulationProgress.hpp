#pragma once

#include <cstddef>
#include <string>

#include "src/world/geotime/GeologicalEventType.hpp"

// Progress/cancellation state for geological timeline simulation. Emitted
// between events (and during selected-age evaluation) for UI/background jobs.
struct GeologicalSimulationProgress {
    bool valid = false;
    bool running = false;
    bool paused = false;
    bool cancelled = false;
    bool failed = false;
    std::size_t completedEvents = 0;
    std::size_t totalEvents = 0;
    std::string currentEventId;
    GeologicalEventType currentEventType = GeologicalEventType::TectonicUplift;
    float progress = 0.0f;
    double elapsedYears = 0.0;
    double ageMa = 0.0;
    std::string message;
};
