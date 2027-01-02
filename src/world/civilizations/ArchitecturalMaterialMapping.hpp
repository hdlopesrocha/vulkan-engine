#pragma once

#include <string>

#include "src/world/civilizations/ArchitecturalMaterialRole.hpp"

// Explicit resolution of a HistoricalDatabase material ID to an architectural
// material role. `known` distinguishes database materials from controlled
// fallback; `reason`/`limitation` document intentional approximations.
struct ArchitecturalMaterialMapping {
    std::string requestedId;
    ArchitecturalMaterialRole role = ArchitecturalMaterialRole::StoneWall;
    bool known = false;
    bool fallback = false;
    std::string reason;
    std::string limitation;
};

ArchitecturalMaterialMapping architecturalMaterialMappingForHistorical(
    const std::string& historicalMaterialId, bool whitewashed, bool volcanic);
bool architecturalMaterialIsKnownHistorical(const std::string& historicalMaterialId);
