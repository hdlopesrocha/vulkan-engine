#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

struct GardenPlanting {
    enum class Layer { Tree, Shrub, Hedge, Flower, Herb, Vine, Aquatic, Lawn, Bed, CropOrchard };
    std::string id;
    std::string plantId;      // historical database garden plant id or species hint
    Layer layer = Layer::Shrub;
    glm::vec3 position{0.0f};
    float radius = 0.6f;
    float height = 1.2f;
    float rotationDeg = 0.0f;
    bool clipped = false;
    bool potted = false;
    std::string pattern;      // grid, row, clump, grove, parterre, border, espalier, orchard
    std::string season;
    std::string lightNote;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
const char* gardenPlantingLayerName(GardenPlanting::Layer layer);
GardenPlanting::Layer gardenPlantingLayerFromName(const std::string& name);
