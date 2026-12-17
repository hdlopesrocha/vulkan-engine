#pragma once

#include <glm/glm.hpp>

// One studio lamp. Directional lights use azimuth/elevation (elevation above
// the horizon in degrees); point lights use position/range.
struct LabStudioLight {
    bool enabled = true;
    bool point = false;
    float intensity = 1.0f;
    glm::vec3 color{1.0f, 1.0f, 1.0f};
    float azimuthDeg = 45.0f;
    float elevationDeg = 40.0f;
    glm::vec3 position{200.0f, 160.0f, 220.0f};
    float range = 900.0f;
    glm::vec3 attenuation{1.0f, 0.002f, 0.00002f};
};
