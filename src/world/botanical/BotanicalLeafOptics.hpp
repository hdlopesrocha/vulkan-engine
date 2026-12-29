#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Species-aware leaf optical properties for procedural transmission,
// backlighting, thickness attenuation and seasonal material response.
struct BotanicalLeafOptics {
    std::string speciesId;
    std::string scientificName;
    tree::TreeSpeciesId legacySpecies = tree::TreeSpeciesId::GenericBroadleaf;
    float thickness = 0.25f;        // normalized 0 thin .. 1 thick/leathery
    float translucency = 0.35f;     // 0 opaque .. 1 highly transmitting
    float backlightStrength = 0.20f;
    float diffuseTransmission = 0.18f;
    float roughness = 0.55f;
    float specular = 0.20f;
    float waxiness = 0.20f;
    float wetDarkening = 0.20f;
    float wetTransmissionLoss = 0.15f;
    float seasonalDrop = 0.0f;
    bool needleOrScale = false;
    glm::vec3 frontColor{0.16f, 0.36f, 0.08f};
    glm::vec3 backColor{0.32f, 0.48f, 0.18f};
    glm::vec3 transmissionColor{0.42f, 0.56f, 0.12f};
    glm::vec3 autumnColor{0.58f, 0.36f, 0.08f};

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
