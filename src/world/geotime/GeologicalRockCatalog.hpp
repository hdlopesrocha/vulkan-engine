#pragma once

#include "src/world/geotime/GeologicalDepositType.hpp"
#include "src/world/geotime/GeologicalRockProperties.hpp"
#include "src/world/geotime/GeologicalRockType.hpp"

// Static catalogue of configurable geological rock presets. Reuses
// GeologicalClass/geologicalMaterialKey for material mapping; does not add a
// parallel material system.
class GeologicalRockCatalog {
public:
    static const GeologicalRockProperties& properties(GeologicalRockType type);
    static const GeologicalRockProperties& presetByKey(const char* key);
    static const char* materialKey(GeologicalRockType type);
    // Maps a deposit origin to a sensible default rock preset.
    static GeologicalRockType rockTypeForDeposit(GeologicalDepositType deposit);
    // Applies rock-derived resistance/fracture/weathering defaults to a new
    // layer while preserving explicit deposit/material fields.
    static GeologicalRockProperties propertiesForDeposit(
        GeologicalDepositType deposit, GeologicalRockType overrideType,
        bool hasOverride);
};
