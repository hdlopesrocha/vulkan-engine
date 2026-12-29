#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/environment/GeologicalClass.hpp"

// Delta lobe formed where a channel discharges sediment into standing water.
struct HydrologyDeltaLobe {
    std::uint32_t id = 0u;
    std::uint32_t channelId = 0u;
    std::uint32_t mouthCell = 0xffffffffu;
    glm::vec2 mouth{0.0f};
    glm::vec2 direction{0.0f};
    float radiusMeters = 0.0f;
    float thicknessMeters = 0.0f;
    float volumeCubicMeters = 0.0f;
    float progradationMeters = 0.0f;
    bool active = true;
    int formationStep = 0;
    float initialWaterLevel = 0.0f;
    std::uint32_t sourceLakeId = 0u;
    GeologicalClass provenanceClass = GeologicalClass::Unknown;
    std::vector<std::uint32_t> distributaryIds;
};
