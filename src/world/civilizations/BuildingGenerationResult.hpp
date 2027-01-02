#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/ArchitecturalValidationReport.hpp"
#include "src/world/civilizations/BuildingCapabilityState.hpp"
#include "src/world/civilizations/BuildingDiagnostic.hpp"
#include "src/world/civilizations/BuildingGenerationStatus.hpp"

// Result of one shared building-program request. Carries the existing
// ArchitecturalPlan/.vkmodel domain representation plus explicit status,
// capability state, resolved historical context, warnings and diagnostics.
struct BuildingGenerationResult {
    BuildingGenerationStatus status = BuildingGenerationStatus::InternalError;
    std::string requestedTypologyId;
    std::string requestedStyleId;
    std::string requestedRegionId;
    std::string requestedPeriodId;
    int requestedYear = -1000000;
    uint64_t seed = 0;
    std::string programId;
    std::string generatorId;
    BuildingCapabilityState capabilityState = BuildingCapabilityState::Unsupported;
    std::string resolvedTypologyId;
    std::string resolvedStyleId;
    std::string resolvedRegionId;
    std::string resolvedPeriodId;
    int resolvedYear = -1000000;
    ArchitecturalPlan plan;
    ArchitecturalValidationReport validation;
    std::vector<std::string> warnings;
    std::vector<BuildingDiagnostic> diagnostics;

    bool succeeded() const { return buildingGenerationSucceeded(status); }
    bool hasWarnings() const;
    void addWarning(const std::string& message);
    void addDiagnostic(const std::string& code, const std::string& message,
                       const std::string& subject, bool error);
    geojson::Value toJson() const;
};
