#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// One material assignment slot on a garment (body fabric, ribbing, lining,
// sole...). Geometry components reference slots by stable string id; the
// profile key resolves through the fabric/material library (Phase 5) while
// colour/override fields remain independent of geometry.
struct GarmentMaterialSlot {
    std::string slot = "body";
    std::string profile = "cotton";
    std::string materialReference;  // optional existing engine material/profile id
    glm::vec3 baseColor{0.55f, 0.55f, 0.55f};
    std::string pattern = "solid";
    float colorVariation = 0.35f;
    float surfaceDetail = 1.0f;
    bool wearEnabled = true;
    geojson::Value extraFields;

    void sanitize();
    bool validate(std::string* error = nullptr) const;
    uint64_t contentHash() const;
};
