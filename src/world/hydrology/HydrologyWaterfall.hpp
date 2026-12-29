#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// River knickpoint/waterfall approximation tracked along a dynamic channel.
// Created at abrupt slope/resistance geological boundaries; retreats upstream
// over subsequent steps while lowering the local channel profile continuously.
struct HydrologyWaterfall {
    std::uint32_t id = 0u;
    std::uint32_t channelId = 0u;
    std::uint32_t pointIndex = 0u;
    glm::vec2 position{0.0f};
    float crestElevation = 0.0f;
    float baseElevation = 0.0f;
    float dropHeightMeters = 0.0f;
    float initialDropHeightMeters = 0.0f;
    float retreatMeters = 0.0f;
    float retreatAccumulatorMeters = 0.0f;
    float sourceResistance = 0.55f;
    std::uint8_t geologicalLayerId = 0u;
    bool active = true;
    int formationStep = 0;
};
