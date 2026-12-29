#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

struct GardenStructure {
    enum class Type {
        Wall, Gate, Hedge, Parterre, Border, Path, Terrace, Steps, RetainingWall,
        Pergola, Trellis, Gazebo, Pavilion, Arch, Balustrade, Bench, Statue,
        Planter, Pot, Bridge, GardenStairs, Loggia, Glasshouse, Bandstand,
        Sculpture, HaHa, Compost, ToolShed, AzulejoWall, AzulejoBench, Parapet,
        Fence, Ruin, Allée, Bosquet, Bed, Label, Fountain, Well, Lawn
    };
    std::string id;
    Type type = Type::Wall;
    glm::vec3 position{0.0f};
    glm::vec3 size{1.0f, 1.0f, 1.0f};
    float rotationDeg = 0.0f;
    int terraceLevel = 0;
    bool clipped = false;
    std::string material; // stone, whitewash, hedge, timber, azulejo, glass, brick...
    std::string label;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
const char* gardenStructureTypeName(GardenStructure::Type t);
GardenStructure::Type gardenStructureTypeFromName(const std::string& name);
