#pragma once

#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/ArchitecturalStyleProfile.hpp"
#include "src/world/civilizations/ArchitecturalValidationReport.hpp"
#include "src/world/civilizations/ResidentialBuildingConfig.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Complete generated residential building: resolved historical context,
// style/regional profile, procedural plan and validation report.
struct ResidentialBuilding {
    ResidentialBuildingConfig config;
    ArchitecturalStyleProfile profile;
    ArchitecturalPlan plan;
    ArchitecturalValidationReport validation;
    std::string resolvedStyleId;
    std::string resolvedPeriodId;
    std::string resolvedRegionId;
    int resolvedYear = -1000000;
    EvidenceLevel evidence = EvidenceLevel::Unspecified;

    bool valid() const { return validation.valid() && !plan.primitives.empty(); }
};
