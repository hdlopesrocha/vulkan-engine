#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/clothing/GarmentFabricFamily.hpp"
#include "src/core/clothing/GarmentFabricPattern.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Data-driven fabric definition independent of garment geometry: PBR surface
// response, procedural textile pattern parameters, detail scale and optional
// wear/fade/stitch controls. Same fabric is reusable across garments; a
// garment can switch fabric without rebuilding geometry.
struct GarmentFabricProfile {
    std::string id;
    std::string name;
    GarmentFabricFamily family = GarmentFabricFamily::Cotton;
    GarmentFabricPattern pattern = GarmentFabricPattern::PlainWeave;
    glm::vec3 baseColor{0.72f, 0.72f, 0.70f};
    float roughness = 0.82f;
    float metallic = 0.0f;
    float specular = 0.35f;
    float normalStrength = 0.35f;
    float bumpStrength = 0.28f;
    float aoStrength = 0.30f;
    float surfaceVariation = 0.30f;
    float weaveScale = 120.0f;
    float orientationDeg = 0.0f;
    float patternContrast = 0.40f;
    float roughnessVariation = 0.25f;
    float detailScale = 1.0f;
    float wearAmount = 0.10f;
    float fadeAmount = 0.10f;
    float fuzz = 0.15f;
    geojson::Value extraFields;

    void sanitize();
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
    uint64_t contentHash() const;
};
