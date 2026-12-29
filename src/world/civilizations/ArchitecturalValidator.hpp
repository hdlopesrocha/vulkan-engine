#pragma once

#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/ArchitecturalStyleProfile.hpp"
#include "src/world/civilizations/ArchitecturalValidationReport.hpp"
#include "src/world/civilizations/ResidentialBuildingConfig.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Structural, dimensional and historical validation of generated architectural
// plans. Historical checks are driven by the database and style profile.
class ArchitecturalValidator {
public:
    static ArchitecturalValidationReport validate(
        const HistoricalDatabase* db,
        const ResidentialBuildingConfig& config,
        const ArchitecturalStyleProfile& profile,
        const ArchitecturalPlan& plan,
        int resolvedYear);
private:
    static void validateGeometry(const ArchitecturalStyleProfile& profile,
                                 const ArchitecturalPlan& plan,
                                 ArchitecturalValidationReport& report);
    static void validateHistorical(const HistoricalDatabase* db,
                                   const ResidentialBuildingConfig& config,
                                   const ArchitecturalStyleProfile& profile,
                                   const ArchitecturalPlan& plan,
                                   int resolvedYear,
                                   ArchitecturalValidationReport& report);
};
