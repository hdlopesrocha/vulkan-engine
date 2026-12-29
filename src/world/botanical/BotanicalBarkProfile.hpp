#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalBarkModel.hpp"
#include "src/world/botanical/BotanicalBarkQuery.hpp"
#include "src/world/botanical/BotanicalBarkSample.hpp"

// Species-specific procedural bark model parameters. The profile selects one
// distinct construction model (cork plates, dense holm-oak fissures, twisted
// olive ridges, pine layered plates, peeling strawberry-tree flakes) rather
// than only a palette.
struct BotanicalBarkProfile {
    std::string speciesId;
    BotanicalBarkModel model = BotanicalBarkModel::Generic;
    int materialBase = 30;

    // Appearance palettes (linear RGB).
    glm::vec3 youngColor{0.36f, 0.33f, 0.28f};
    glm::vec3 matureColor{0.30f, 0.26f, 0.21f};
    glm::vec3 fissureColor{0.08f, 0.065f, 0.05f};
    glm::vec3 exposedColor{0.45f, 0.25f, 0.14f};
    glm::vec3 mossColor{0.14f, 0.25f, 0.08f};
    glm::vec3 lichenColor{0.55f, 0.58f, 0.46f};

    // Geometry/model controls.
    float roughness = 0.9f;
    float fissureDepth = 0.65f;
    float fissureDensity = 4.0f;
    float plateScale = 1.0f;
    float plateIrregularity = 0.5f;
    float ridgeVerticality = 0.7f;
    float corkThickness = 0.0f;
    float corkRemovalRate = 0.0f;
    float peelAmount = 0.0f;
    float twist = 0.0f;
    float knotTendency = 0.1f;
    float lenticelAmount = 0.2f;
    float detailScale = 4.0f;
    float moistureDarkening = 0.35f;
    float mossAffinity = 0.2f;
    float lichenAffinity = 0.2f;
    float youngToMatureAge = 0.45f;

    bool validate(std::string* error = nullptr) const;
    BotanicalBarkSample sample(const BotanicalBarkQuery& query,
                               const glm::vec2& uv) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
