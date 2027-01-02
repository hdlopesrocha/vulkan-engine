#pragma once

#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// One posed wing (pair/side) in animal-local metres. `rotation` maps rest wing
// directions (feathers/membrane normals) into the posed body frame; root, mid
// and tip are the posed leading-edge points used by the builder.
struct WildlifeWingPose {
    bool valid = false;
    std::uint8_t wingPairIndex = 0u;
    int8_t side = 0;
    float extension = 0.0f; // 0 folded .. 1 extended
    float flapDeg = 0.0f;
    glm::vec3 root{0.0f};
    glm::vec3 mid{0.0f};
    glm::vec3 tip{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
};
