#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "src/world/geotime/GeologicalCheckpoint.hpp"
#include "src/world/geotime/GeologicalState.hpp"

// Complete result of a geological timeline run. The initial and final states
// plus bounded checkpoints are retained; intermediate iterations are not.
struct GeologicalEvolutionResult {
    bool valid = false;
    std::shared_ptr<const GeologicalState> initialState;
    std::shared_ptr<const GeologicalState> finalState;
    std::vector<GeologicalCheckpoint> checkpoints;
    std::size_t totalEvents = 0;
    std::size_t completedEvents = 0;
    double simulationMs = 0.0;
    double initialStateMemoryBytes = 0.0;
    std::string error;

    const GeologicalCheckpoint* findCheckpoint(const std::string& name) const {
        for (const GeologicalCheckpoint& checkpoint : checkpoints) {
            if (checkpoint.name == name) return &checkpoint;
        }
        return nullptr;
    }
};
