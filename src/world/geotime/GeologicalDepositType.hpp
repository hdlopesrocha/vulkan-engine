#pragma once

#include <cstdint>
#include <cstring>

#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/SurfaceSubstrate.hpp"

// Semantic origin of a strata layer/deposit. Deliberately approximate
// geological classes, not verified mineral identification. Each deposit maps
// to the existing GeologicalClass/material-key system for consumers.
enum class GeologicalDepositType : std::uint8_t {
    InitialSubstrate = 0,
    Sedimentary,
    Alluvial,
    Sand,
    Gravel,
    Volcanic,
    GlacialTill,
    CoastalSediment,
    Weathered,
    Count
};

inline constexpr std::size_t kGeologicalDepositTypeCount =
    static_cast<std::size_t>(GeologicalDepositType::Count);

inline const char* geologicalDepositTypeName(GeologicalDepositType type) {
    switch (type) {
        case GeologicalDepositType::InitialSubstrate:
            return "Initial Substrate";
        case GeologicalDepositType::Sedimentary: return "Sedimentary";
        case GeologicalDepositType::Alluvial: return "Alluvial";
        case GeologicalDepositType::Sand: return "Sand";
        case GeologicalDepositType::Gravel: return "Gravel";
        case GeologicalDepositType::Volcanic: return "Volcanic";
        case GeologicalDepositType::GlacialTill: return "Glacial Till";
        case GeologicalDepositType::CoastalSediment:
            return "Coastal Sediment";
        case GeologicalDepositType::Weathered: return "Weathered";
        default: return "?";
    }
}

inline const char* geologicalDepositTypeKey(GeologicalDepositType type) {
    switch (type) {
        case GeologicalDepositType::InitialSubstrate:
            return "initial-substrate";
        case GeologicalDepositType::Sedimentary: return "sedimentary";
        case GeologicalDepositType::Alluvial: return "alluvial";
        case GeologicalDepositType::Sand: return "sand";
        case GeologicalDepositType::Gravel: return "gravel";
        case GeologicalDepositType::Volcanic: return "volcanic";
        case GeologicalDepositType::GlacialTill: return "glacial-till";
        case GeologicalDepositType::CoastalSediment:
            return "coastal-sediment";
        case GeologicalDepositType::Weathered: return "weathered";
        default: return "initial-substrate";
    }
}

inline GeologicalDepositType geologicalDepositTypeFromKey(const char* key) {
    if (!key) return GeologicalDepositType::InitialSubstrate;
    for (int i = 0; i < static_cast<int>(kGeologicalDepositTypeCount); ++i) {
        const auto type = static_cast<GeologicalDepositType>(i);
        if (std::strcmp(key, geologicalDepositTypeKey(type)) == 0)
            return type;
    }
    return GeologicalDepositType::InitialSubstrate;
}

inline GeologicalClass geologicalClassForDeposit(GeologicalDepositType type) {
    switch (type) {
        case GeologicalDepositType::Sedimentary: return GeologicalClass::Sedimentary;
        case GeologicalDepositType::Alluvial: return GeologicalClass::AlluvialDeposit;
        case GeologicalDepositType::Sand: return GeologicalClass::Sand;
        case GeologicalDepositType::Gravel: return GeologicalClass::Gravel;
        case GeologicalDepositType::Volcanic: return GeologicalClass::ExposedRock;
        case GeologicalDepositType::GlacialTill: return GeologicalClass::Gravel;
        case GeologicalDepositType::CoastalSediment: return GeologicalClass::Sand;
        case GeologicalDepositType::Weathered: return GeologicalClass::Soil;
        case GeologicalDepositType::InitialSubstrate:
        default:
            return GeologicalClass::Sedimentary;
    }
}

inline const char* geologicalDepositMaterialKey(GeologicalDepositType type) {
    return geologicalMaterialKey(geologicalClassForDeposit(type));
}

inline SurfaceSubstrate surfaceSubstrateForDeposit(GeologicalDepositType type) {
    switch (type) {
        case GeologicalDepositType::Sedimentary: return SurfaceSubstrate::Loam;
        case GeologicalDepositType::Alluvial: return SurfaceSubstrate::Alluvium;
        case GeologicalDepositType::Sand: return SurfaceSubstrate::Sand;
        case GeologicalDepositType::Gravel:
        case GeologicalDepositType::GlacialTill:
            return SurfaceSubstrate::Gravel;
        case GeologicalDepositType::Volcanic:
        case GeologicalDepositType::InitialSubstrate:
            return SurfaceSubstrate::Bedrock;
        case GeologicalDepositType::CoastalSediment:
            return SurfaceSubstrate::Sand;
        case GeologicalDepositType::Weathered: return SurfaceSubstrate::Organic;
        default: return SurfaceSubstrate::Bedrock;
    }
}

// Dimensionless procedural resistance proxy [0,1] used by the geological
// resistance provider and strata sampling (not a measured rock property).
inline float geologicalDepositResistance(GeologicalDepositType type) {
    switch (type) {
        case GeologicalDepositType::InitialSubstrate: return 0.65f;
        case GeologicalDepositType::Sedimentary: return 0.55f;
        case GeologicalDepositType::Alluvial: return 0.28f;
        case GeologicalDepositType::Sand: return 0.32f;
        case GeologicalDepositType::Gravel: return 0.42f;
        case GeologicalDepositType::Volcanic: return 0.85f;
        case GeologicalDepositType::GlacialTill: return 0.38f;
        case GeologicalDepositType::CoastalSediment: return 0.30f;
        case GeologicalDepositType::Weathered: return 0.22f;
        default: return 0.50f;
    }
}
