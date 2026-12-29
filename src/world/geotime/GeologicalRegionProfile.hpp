#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/geotime/GeologicalRockType.hpp"

// Compact hierarchical regional geological descriptor. Stores summaries and
// layer/deformation metadata for a region instead of duplicating a full
// geological grid per chunk; local detailed queries stay in GeologicalState.
struct GeologicalRegionProfile {
    struct LayerSummary {
        std::uint32_t id = 0u;
        std::string name;
        GeologicalRockType rockType = GeologicalRockType::Granite;
        GeologicalClass materialClass = GeologicalClass::ExposedRock;
        double depositionAgeMa = 0.0;
        float meanThicknessMeters = 0.0f;
        float maxThicknessMeters = 0.0f;
        float meanResistance = 0.65f;
        bool unconformityBelow = false;
    };

    bool valid = false;
    BoundingBox bounds;
    std::uint64_t cells = 0;
    GeologicalRockType dominantRockType = GeologicalRockType::Granite;
    float meanElevationMeters = 0.0f;
    float minElevationMeters = 0.0f;
    float maxElevationMeters = 0.0f;
    float meanUpliftMeters = 0.0f;
    float meanSubsidenceMeters = 0.0f;
    float meanFoldingMeters = 0.0f;
    float meanFaultDisplacementMeters = 0.0f;
    float meanResistance = 0.65f;
    float meanPorosity = 0.03f;
    float meanPermeability = 0.08f;
    float meanWeatheringSusceptibility = 0.35f;
    std::uint32_t foldCount = 0u;
    std::uint32_t faultCount = 0u;
    std::uint64_t eventCount = 0u;
    std::vector<LayerSummary> layers;

    // Approximate bytes owned by this compact descriptor.
    std::size_t memoryBytes() const;
};
