#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Historically appropriate water-management feature connected to plots.
struct IrrigationFeature {
    enum class Type {
        Well, WaterTank, Reservoir, IrrigationChannel, Ditch, Aqueduct, Levada,
        Acequia, WaterWheel, WaterMill, Trough, Cistern
    };
    std::string id;
    Type type = Type::Well;
    glm::vec3 position{0.0f};
    glm::vec3 size{1.0f, 0.5f, 1.0f};
    int terraceLevel = 0;
    bool gravityFed = false;
    bool powered = false;
    std::vector<std::string> connectedPlotIds;
    std::string label;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
const char* irrigationFeatureTypeName(IrrigationFeature::Type t);
IrrigationFeature::Type irrigationFeatureTypeFromName(const std::string& name);
