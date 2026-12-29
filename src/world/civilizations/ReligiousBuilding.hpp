#pragma once

#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/ArchitecturalValidationReport.hpp"
#include "src/world/civilizations/ReligiousArchitectureProfile.hpp"
#include "src/world/civilizations/ReligiousBuildingConfig.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

struct ReligiousBuilding {
    ReligiousBuildingConfig config;
    ReligiousArchitectureProfile profile;
    ArchitecturalPlan plan;
    ArchitecturalValidationReport validation;
    std::string resolvedStyleId;
    std::string resolvedPeriodId;
    std::string resolvedRegionId;
    int resolvedYear = -1000000;
    EvidenceLevel evidence = EvidenceLevel::Unspecified;
    bool valid() const { return validation.valid() && !plan.primitives.empty(); }
};
