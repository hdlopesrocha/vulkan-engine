#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/geotime/GeologicalEventType.hpp"

// Compact deterministic result summary for one applied event. Full grids are
// not duplicated here; per-cell results live in GeologicalState fields and
// layer thickness grids, and replay from the timeline reproduces them.
struct GeologicalEventRecord {
    std::string id;
    std::string label;
    GeologicalEventType type = GeologicalEventType::TectonicUplift;
    double startTimeYears = 0.0;
    double durationYears = 0.0;
    double appliedFraction = 0.0;
    bool enabled = true;
    std::uint32_t seed = 0u;
    std::size_t impactedCells = 0u;
    float minHeightDeltaMeters = 0.0f;
    float maxHeightDeltaMeters = 0.0f;
    double upliftVolumeMeters3 = 0.0;
    double subsidenceVolumeMeters3 = 0.0;
    double erodedVolumeMeters3 = 0.0;
    double depositedVolumeMeters3 = 0.0;
    float glacierExtentAreaMeters2 = 0.0f;
    float finalSeaLevelMeters = 0.0f;
    std::uint32_t createdLayerId = 0u;
    std::string createdStructureId;
    std::string message;

    geojson::Value toJson() const;
};
