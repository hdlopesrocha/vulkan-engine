#include "src/world/geotime/GeologicalRockCatalog.hpp"

#include <array>

#include "src/world/environment/GeologicalClass.hpp"

namespace {

constexpr std::array<GeologicalRockProperties, kGeologicalRockTypeCount>
makeCatalog() {
    std::array<GeologicalRockProperties, kGeologicalRockTypeCount> c{};
    auto set = [&](GeologicalRockType type, std::uint8_t ageRank,
                   float strength, float porosity, float permeability,
                   float weathering, float fracture, float sediment,
                   float resistance, float retention, float drainage,
                   GeologicalClass material) {
        GeologicalRockProperties& p = c[static_cast<std::size_t>(type)];
        p.rockType = type;
        p.relativeAgeRank = ageRank;
        p.rockStrength = strength;
        p.porosity = porosity;
        p.permeability = permeability;
        p.weatheringSusceptibility = weathering;
        p.fractureDensity = fracture;
        p.sedimentCharacter = sediment;
        p.erosionResistance = resistance;
        p.waterRetention = retention;
        p.drainage = drainage;
        p.materialClass = material;
    };
    set(GeologicalRockType::Granite, 0u, 0.90f, 0.02f, 0.05f, 0.35f, 0.45f,
        0.05f, 0.86f, 0.10f, 0.90f, GeologicalClass::ExposedRock);
    set(GeologicalRockType::Limestone, 2u, 0.65f, 0.12f, 0.35f, 0.60f, 0.55f,
        0.15f, 0.62f, 0.35f, 0.55f, GeologicalClass::Sedimentary);
    set(GeologicalRockType::Sandstone, 3u, 0.55f, 0.18f, 0.50f, 0.55f, 0.50f,
        0.25f, 0.52f, 0.30f, 0.70f, GeologicalClass::Sedimentary);
    set(GeologicalRockType::Shale, 4u, 0.35f, 0.08f, 0.08f, 0.70f, 0.65f,
        0.35f, 0.35f, 0.45f, 0.25f, GeologicalClass::Sedimentary);
    set(GeologicalRockType::Basalt, 1u, 0.95f, 0.04f, 0.10f, 0.45f, 0.60f,
        0.05f, 0.88f, 0.15f, 0.65f, GeologicalClass::ExposedRock);
    set(GeologicalRockType::Metamorphic, 1u, 0.85f, 0.03f, 0.06f, 0.32f, 0.55f,
        0.05f, 0.82f, 0.12f, 0.80f, GeologicalClass::ExposedRock);
    set(GeologicalRockType::UnconsolidatedSediment, 6u, 0.12f, 0.40f, 0.80f,
        0.15f, 0.10f, 1.00f, 0.20f, 0.55f, 0.85f, GeologicalClass::Soil);
    return c;
}

const std::array<GeologicalRockProperties, kGeologicalRockTypeCount>&
catalog() {
    static const auto table = makeCatalog();
    return table;
}

} // namespace

const GeologicalRockProperties& GeologicalRockCatalog::properties(
    GeologicalRockType type) {
    const std::size_t index = static_cast<std::size_t>(type);
    const auto& table = catalog();
    return table[index < table.size() ? index : 0u];
}

const GeologicalRockProperties& GeologicalRockCatalog::presetByKey(
    const char* key) {
    return properties(geologicalRockTypeFromKey(key));
}

const char* GeologicalRockCatalog::materialKey(GeologicalRockType type) {
    return geologicalMaterialKey(properties(type).materialClass);
}

GeologicalRockType GeologicalRockCatalog::rockTypeForDeposit(
    GeologicalDepositType deposit) {
    switch (deposit) {
        case GeologicalDepositType::InitialSubstrate:
            return GeologicalRockType::Metamorphic;
        case GeologicalDepositType::Sedimentary:
            return GeologicalRockType::Limestone;
        case GeologicalDepositType::Alluvial:
            return GeologicalRockType::UnconsolidatedSediment;
        case GeologicalDepositType::Sand:
            return GeologicalRockType::Sandstone;
        case GeologicalDepositType::Gravel:
            return GeologicalRockType::UnconsolidatedSediment;
        case GeologicalDepositType::Volcanic:
            return GeologicalRockType::Basalt;
        case GeologicalDepositType::GlacialTill:
            return GeologicalRockType::UnconsolidatedSediment;
        case GeologicalDepositType::CoastalSediment:
            return GeologicalRockType::Sandstone;
        case GeologicalDepositType::Weathered:
            return GeologicalRockType::UnconsolidatedSediment;
        default:
            return GeologicalRockType::Metamorphic;
    }
}

GeologicalRockProperties GeologicalRockCatalog::propertiesForDeposit(
    GeologicalDepositType deposit, GeologicalRockType overrideType,
    bool hasOverride) {
    const GeologicalRockType type =
        hasOverride ? overrideType : rockTypeForDeposit(deposit);
    GeologicalRockProperties props = properties(type);
    // Preserve the existing deposit material class for existing consumers;
    // explicit rock type still supplies properties.
    props.materialClass = geologicalClassForDeposit(deposit);
    return props;
}
