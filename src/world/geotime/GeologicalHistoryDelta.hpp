#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/geotime/GeologicalEventType.hpp"
#include "src/world/geotime/GeologicalTimePoint.hpp"

// Compact historical delta metadata for one applied geological event. Stores
// sparse region bounds and summary volumes/deltas instead of duplicating the
// full terrain grid; deterministic reconstruction replays events/checkpoints.
struct GeologicalHistoryDelta {
    std::string eventId;
    std::string label;
    GeologicalEventType type = GeologicalEventType::TectonicUplift;
    GeologicalTimePoint startTime;
    GeologicalTimePoint endTime;
    GeologicalTimePoint recordedAt;
    BoundingBox region;
    bool hasRegion = false;
    std::uint64_t impactedCells = 0;
    float minHeightDeltaMeters = 0.0f;
    float maxHeightDeltaMeters = 0.0f;
    double upliftVolumeMeters3 = 0.0;
    double subsidenceVolumeMeters3 = 0.0;
    double erodedVolumeMeters3 = 0.0;
    double depositedVolumeMeters3 = 0.0;
    std::uint32_t createdLayerId = 0u;
    std::string createdStructureId;

    std::size_t memoryBytes() const;
};
