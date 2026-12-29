#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/geotime/GeologicalEvent.hpp"
#include "src/world/geotime/GeologicalPreset.hpp"
#include "src/world/geotime/GeologicalRockType.hpp"

// Geological timeline configuration serialized as
// terrainConfiguration.geologicalTime. Canonical event times are elapsed years
// from simulation start; startAgeMa/endAgeMa are geological age labels at those
// endpoints (start older than end). Disabled by default for exact legacy
// terrain parity.
struct GeologicalTimelineConfig {
    bool enabled = false;
    std::uint32_t seed = 0x47454F54u; // "GEOT"
    double startAgeMa = 20.0;
    double endAgeMa = 0.0;
    float resolutionMeters = 256.0f;
    float waterLevelMeters = 0.0f;
    float initialSubstrateThicknessMeters = 2048.0f;
    float substrateResistance = 0.65f;
    GeologicalRockType substrateRockType = GeologicalRockType::Metamorphic;
    double checkpointIntervalYears = 2.0e6;
    int maxCheckpoints = 8;
    float simulationSpeed = 1.0f;
    float fallbackTemperatureC = 8.0f;
    GeologicalPreset preset = GeologicalPreset::AncientMountainRange;
    std::vector<GeologicalEvent> events;

    void sanitize();

    // Duration between startAgeMa and endAgeMa in years (>= 1).
    double durationYears() const;
    double ageMaAtElapsed(double elapsedYears) const;
    double elapsedYearsAtAgeMa(double ageMa) const;

    // Validation: unique ids, valid event ranges, known non-self dependencies
    // and acyclic dependency graph, all within timeline bounds.
    bool validate(std::string* error = nullptr) const;

    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
