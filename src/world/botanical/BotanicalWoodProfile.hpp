#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalBarkQuery.hpp"
#include "src/world/botanical/BotanicalWoodSample.hpp"

// Species-aware procedural wood and under-bark structure (grain, rings,
// knots, branch scars, decay and cut/exposed surfaces). Local coordinates:
// p.x/p.z are cross-section coordinates, p.y runs along the grain.
struct BotanicalWoodProfile {
    std::string speciesId;
    glm::vec3 earlyColor{0.48f, 0.31f, 0.16f};
    glm::vec3 lateColor{0.26f, 0.16f, 0.08f};
    glm::vec3 exposedColor{0.42f, 0.27f, 0.15f};
    glm::vec3 cutColor{0.62f, 0.45f, 0.27f};
    glm::vec3 decayColor{0.25f, 0.21f, 0.16f};
    float ringSpacing = 14.0f;
    float ringContrast = 0.55f;
    float grainStrength = 0.55f;
    float grainScale = 18.0f;
    float knotDensity = 0.15f;
    float scarDensity = 0.12f;
    float poreDensity = 0.25f;
    float roughness = 0.86f;
    float decayRate = 0.2f;
    float moistureDarkening = 0.3f;

    bool validate(std::string* error = nullptr) const;
    BotanicalWoodSample sample(const BotanicalBarkQuery& query,
                               const glm::vec3& local,
                               bool cutSurface = false) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
