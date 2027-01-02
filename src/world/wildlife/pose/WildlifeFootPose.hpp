#pragma once

#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// Per-foot support state and posed contact transform from the stance/swing
// solver. Position is the posed terminal limb node in animal-local metres;
// rotation is an extra local rotation applied after the rest foot basis.
// Terrain fields distinguish a desired gait target from a confirmed traversable
// surface contact and a Task 04 planar fallback.
struct WildlifeFootPose {
    bool valid = false;
    bool stance = false;        // planted phase (support plane or terrain contact)
    bool swing = false;         // airborne swing phase
    bool contact = false;       // currently touching confirmed ground/plane
    bool contactSolved = false; // false for far LOD / flight / invalid target
    float stanceFraction = 0.0f;
    float swingProgress = 0.0f;
    float liftMeters = 0.0f;
    float strideMeters = 0.0f;
    glm::vec3 position{0.0f};
    glm::vec3 supportPoint{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};

    // Task 05 terrain/contact diagnostics (explicit, never fabricated).
    glm::vec3 desiredPoint{0.0f};       // nominal local gait target
    glm::vec3 desiredWorldPoint{0.0f};  // desired target in world metres
    glm::vec3 groundNormal{0.0f, 1.0f, 0.0f}; // local space surface normal
    std::uint8_t groundStatus = 5u;     // WildlifeGroundStatus value
    bool terrainSampleValid = false;    // provider returned valid surface
    bool terrainDirectSample = false;   // near LOD direct per-foot sample
    bool terrainContact = false;        // contact backed by provider sample
    bool unreachable = false;           // target outside reach/joint limits
};
