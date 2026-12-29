#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Boundary, circulation, terrace and auxiliary rural structure.
struct AgriculturalStructure {
    enum class Type {
        StoneWall, DryStoneTerrace, RetainingWall, Hedge, Fence, Ditch, Path,
        AccessTrack, FieldGate, WaterTrough, Eira, Espigueiro, BoundaryMarker,
        Windbreak, StorageMound, ToolShed, AnimalShelter, WellHead, CisternLid
    };
    std::string id;
    Type type = Type::StoneWall;
    glm::vec3 position{0.0f};
    glm::vec3 size{1.0f, 0.6f, 0.2f};
    float rotationDeg = 0.0f;
    int terraceLevel = 0;
    std::string material;
    std::string label;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
const char* agriculturalStructureTypeName(AgriculturalStructure::Type t);
AgriculturalStructure::Type agriculturalStructureTypeFromName(const std::string& name);
