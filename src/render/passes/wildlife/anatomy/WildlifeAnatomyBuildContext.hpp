#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

struct WildlifeArticulatedPose;

// World-space placement, sanitized palette and deterministic pose inputs for
// one WildlifeAnatomyBuilder pass. Geometry coordinates in the schema stay in
// normalized anatomical units; the builder converts to metres using
// bodyLengthMeters/bodyHeightMeters and applies the existing animal world
// transform (worldBase + worldRotation * local).
struct WildlifeAnatomyBuildContext {
    float bodyLengthMeters = 1.0f;
    float bodyHeightMeters = 0.8f;
    glm::vec3 worldBase{0.0f};
    glm::quat worldRotation{1.0f, 0.0f, 0.0f, 0.0f};
    std::uint32_t seed = 0u;
    std::array<glm::vec3, 3> palette{{
        {0.46f, 0.36f, 0.24f},
        {0.70f, 0.64f, 0.52f},
        {0.18f, 0.15f, 0.12f}}};
    int lod = 0;
    bool resting = false;
    bool grazing = false;
    bool alert = false;
    bool flying = false;
    float locomotionPhase = 0.0f;
    float gaitAmplitude = 0.0f;

    // Optional CPU articulated pose from WildlifePoseSolver. When non-null and
    // active the builder applies the posed group/limb/foot/wing/tail/head
    // transforms; when null or inactive it executes the exact Task 03 legacy
    // rest/static path (byte-identical idle/rest geometry).
    const WildlifeArticulatedPose* articulatedPose = nullptr;
};
