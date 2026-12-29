#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

struct GardenWaterFeature {
    enum class Type { Fountain, Basin, Pool, Rill, Channel, Canal, Pond, Cascade, WaterStairs, IrrigationChannel, Well, Reservoir, Aqueduct };
    std::string id;
    Type type = Type::Fountain;
    glm::vec3 position{0.0f};
    glm::vec3 size{1.0f, 0.5f, 1.0f};
    int terraceLevel = 0;
    bool central = false;
    bool ornamental = true;
    std::string label;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
const char* gardenWaterFeatureTypeName(GardenWaterFeature::Type t);
GardenWaterFeature::Type gardenWaterFeatureTypeFromName(const std::string& name);
