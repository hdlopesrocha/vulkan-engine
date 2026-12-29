#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/ArchitecturalStyleProfile.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Resolves a geometric style/regional/typology profile from the historical
// database. All historical constraints come from the database; regional
// presets only translate historical descriptions into reusable parameters.
class ArchitecturalStyleCatalog {
public:
    static ArchitecturalStyleProfile resolve(const HistoricalDatabase& db,
                                             const std::string& styleId,
                                             const std::string& regionId,
                                             const std::string& typologyId,
                                             const std::string& periodId);
    static std::vector<std::string> regionalVariants();
    static std::vector<std::string> supportedStyles();
private:
    static void applyRegionPreset(ArchitecturalStyleProfile& profile,
                                  const std::string& regionId);
    static void applyStylePreset(ArchitecturalStyleProfile& profile,
                                 const HistoricalStyle& style);
};
