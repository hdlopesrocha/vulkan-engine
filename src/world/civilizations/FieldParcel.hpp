#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// One cultivated/fallow field parcel in an agricultural landscape.
struct FieldParcel {
    std::string id;
    std::string cropId;        // empty when fallow/pasture
    std::string layoutStyle;   // terraced, irregular, strip, rectangular, open-field, alluvial, orchard-grid, vineyard-rows, montado
    std::string soilType;
    std::string growthStage;
    std::string seasonalState;
    glm::vec3 center{0.0f};
    glm::vec3 size{1.0f, 0.1f, 1.0f};
    int terraceLevel = 0;
    int rotationGroup = 0;
    int rowCount = 0;
    int plantCount = 0;
    bool fallow = false;
    bool pasture = false;
    bool irrigated = false;
    bool terraced = false;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
