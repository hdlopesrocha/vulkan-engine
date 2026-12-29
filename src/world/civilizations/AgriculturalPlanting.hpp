#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Individual crop/vine/tree/pasture planting instance consumed by the existing
// vegetation/tree path (plant id refers to a historical crop id).
struct AgriculturalPlanting {
    enum class Layer { Tree, Vine, Shrub, Herbaceous, Pasture, GroundCover };
    std::string id;
    std::string cropId;
    Layer layer = Layer::Herbaceous;
    glm::vec3 position{0.0f};
    float radius = 0.6f;
    float height = 1.2f;
    int ageYears = 5;
    float rotationDeg = 0.0f;
    std::string growthStage;
    std::string pattern;   // row, grid, grove, terrace-row, boundary-row, montado, hedgerow, clump, broadcast
    int rowIndex = 0;
    float spacingMeters = 1.0f;
    std::string season;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
const char* agriculturalPlantingLayerName(AgriculturalPlanting::Layer layer);
AgriculturalPlanting::Layer agriculturalPlantingLayerFromName(const std::string& name);
