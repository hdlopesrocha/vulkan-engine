#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

// Evaluated final 3D frame and vertical profile layers at one arc-length
// sample of a feature.
struct LinearFeatureSample {
    bool valid = false;
    std::size_t featureIndex = 0;
    std::uint64_t featureId = 0;
    float distance = 0.0f;
    float normalized = 0.0f;
    glm::vec3 position{0.0f};
    glm::vec3 forward{1.0f, 0.0f, 0.0f};
    glm::vec3 lateral{0.0f, 0.0f, 1.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    float width = 0.0f;
    float shoulderWidth = 0.0f;
    float terrainElevation = 0.0f;
    float desiredElevation = 0.0f;
    float adaptedElevation = 0.0f;
    float grade = 0.0f;
    float cutFillMeters = 0.0f;
};
