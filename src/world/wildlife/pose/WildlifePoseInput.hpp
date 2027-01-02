#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/wildlife/WildlifeRenderAnimal.hpp"
#include "src/world/wildlife/WildlifeSpeciesProfile.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.hpp"

// Motion extraction boundary between WildlifeRenderAnimal and the procedural
// pose layer. Contains only deterministic values derived from the immutable
// snapshot/profile/anatomy; it never mutates simulation state or stores
// hidden frame-to-frame state.
struct WildlifePoseInput {
    std::uint64_t animalId = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint8_t behavior = 0u;
    std::uint8_t activity = 0u;
    std::uint8_t developmentalStage = 0u;
    std::uint8_t lod = 0u;

    std::uint64_t deterministicSeed = 0u;
    float scale = 1.0f;
    float bodyLengthMeters = 1.0f;
    float bodyHeightMeters = 0.8f;

    glm::vec2 position{0.0f};
    float elevationMeters = 0.0f;
    glm::vec2 heading{1.0f, 0.0f};
    glm::vec3 groundNormal{0.0f, 1.0f, 0.0f};
    float speedMps = 0.0f;
    float altitudeMeters = 0.0f;
    float locomotionPhase = 0.0f;
    float walkSpeedMps = 0.8f;
    float runSpeedMps = 2.4f;
    float maxSpeedMps = 2.4f;

    float speedNorm = 0.0f;
    float gaitStrength = 0.0f;
    float flightWeight = 0.0f;

    bool moving = false;
    bool resting = false;
    bool grazing = false;
    bool alert = false;
    bool escaping = false;
    bool flying = false; // Task 03 legacy boolean (canFly+hasWings+altitude/escape)
    bool canFly = false;
    bool hasWings = false;
    bool hasTail = false;
    bool hasEars = false;

    // Task 03 legacy builder inputs preserved verbatim for byte-identical
    // rest/idle/resting fallback.
    bool legacyResting = false;
    bool legacyGrazing = false;
    bool legacyAlert = false;
    bool legacyFlying = false;
    float legacyLocomotionPhase = 0.0f;
    float legacyGaitAmplitude = 0.0f;

    static WildlifePoseInput extract(const WildlifeRenderAnimal& animal,
                                     const WildlifeSpeciesProfile& profile,
                                     const WildlifeSpeciesAnatomy& anatomy,
                                     int lod);
};
