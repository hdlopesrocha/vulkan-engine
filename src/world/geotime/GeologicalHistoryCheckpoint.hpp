#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "src/world/geotime/GeologicalState.hpp"
#include "src/world/geotime/GeologicalTimePoint.hpp"

// Shared immutable historical checkpoint. Branch timelines share checkpoints
// by shared_ptr; the GeologicalState bytes are accounted once (through the
// owning timeline's tracked deleter) and are never duplicated on branch
// creation. `resumable` is true only for event-boundary states whose
// nextEventIndex can safely restart deterministic replay.
struct GeologicalHistoryCheckpoint {
    std::string name;
    GeologicalTimePoint time;
    double ageMa = 0.0;
    std::size_t nextEventIndex = 0u;
    bool automatic = false;
    bool resumable = true;
    bool initial = false;
    std::shared_ptr<const GeologicalState> state;
    std::uint64_t generation = 0u;

    std::uint64_t stateBytes() const {
        return state ? static_cast<std::uint64_t>(state->memoryBytes()) : 0u;
    }
};
