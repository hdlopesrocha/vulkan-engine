#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Farm/estate building placement integrated with the residential generator or
// shared architectural components.
struct AgriculturalBuilding {
    enum class Type {
        Farmhouse, EstateHouse, VillaRustica, Barn, Stable, AnimalShelter, Granary,
        Espigueiro, Shed, Workshop, WineCellar, OlivePress, Mill, WaterMill,
        WindMill, DryingFloor, Storage, Eira, Pombal, Palheiro
    };
    std::string id;
    Type type = Type::Barn;
    glm::vec3 position{0.0f};
    glm::vec3 size{4.0f, 3.0f, 3.0f};
    float rotationDeg = 0.0f;
    bool generatedByResidential = false;
    bool connectedToAccessPath = true;
    std::string functionalRole;
    std::string label;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
const char* agriculturalBuildingTypeName(AgriculturalBuilding::Type t);
AgriculturalBuilding::Type agriculturalBuildingTypeFromName(const std::string& name);
