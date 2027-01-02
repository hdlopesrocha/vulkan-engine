#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// Per-foot support state and posed contact transform from the stance/swing
// solver. Position is the posed terminal limb node in animal-local metres;
// rotation is an extra local rotation applied after the rest foot basis.
struct WildlifeFootPose {
    bool valid = false;
    bool stance = false;        // planted phase (support plane contact)
    bool swing = false;         // airborne swing phase
    bool contact = false;       // currently touching the support plane
    bool contactSolved = false; // false for far LOD / flight (no foot IK)
    float stanceFraction = 0.0f;
    float swingProgress = 0.0f;
    float liftMeters = 0.0f;
    float strideMeters = 0.0f;
    glm::vec3 position{0.0f};
    glm::vec3 supportPoint{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
};
