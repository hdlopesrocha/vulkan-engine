#pragma once

#include <memory>
#include <string>
#include <vector>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/geotime/GeologicalSimulationInputs.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"

class HeightFunction;
class MemoryBudgetController;

// Compact runtime diagnostics for the Task 29 deterministic geological
// history timeline: epochs, forward/backward random access, repeated-timestamp
// determinism, checkpoint-assisted vs from-scratch reconstruction, branching,
// regional profiles/chunk continuity, environmental response, serialization
// round-trip and Task 27 memory accounting. Produced by the existing
// GeologicalHistoryTimeline API (no second simulator).
struct GeologicalHistoryDiagnostics {
    bool valid = false;
    bool budgetDenied = false;
    std::string error;
    std::vector<std::string> lines;

    std::string text() const;
};

// Runs the bounded diagnostics once against the timeline API. `budget` is
// optional (non-owning; must outlive the call); all states created by the
// temporary timeline are released before return.
std::shared_ptr<const GeologicalHistoryDiagnostics>
buildGeologicalHistoryDiagnostics(
    const GeologicalTimelineConfig& config,
    const std::shared_ptr<const HeightFunction>& initialTerrain,
    const BoundingBox& bounds,
    const GeologicalSimulationInputs& inputs,
    MemoryBudgetController* budget);
