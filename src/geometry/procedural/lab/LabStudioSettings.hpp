#pragma once

#include <glm/glm.hpp>

#include "src/geometry/procedural/lab/LabStudioLight.hpp"

// Independent studio rig for the Procedural Texture Lab. Applied to the active
// scene's existing lighting::LightCollection and neutral sky settings.
struct LabStudioSettings {
    LabStudioLight key;
    LabStudioLight fill;
    LabStudioLight rim;
    float rigRotationDeg = 0.0f;
    glm::vec3 ambientColor{1.0f, 1.0f, 1.0f};
    float ambientIntensity = 0.30f;
    glm::vec3 backgroundColor{0.16f, 0.17f, 0.19f};
    glm::vec3 zenithColor{0.07f, 0.08f, 0.10f};
    bool shadows = true;

    LabStudioSettings() {
        key.point = false;
        key.azimuthDeg = 45.0f;
        key.elevationDeg = 42.0f;
        key.intensity = 1.10f;
        key.color = glm::vec3(1.0f, 0.98f, 0.94f);

        fill.point = true;
        fill.position = glm::vec3(220.0f, 170.0f, 240.0f);
        fill.range = 1000.0f;
        fill.intensity = 60.0f;
        fill.color = glm::vec3(0.78f, 0.86f, 1.0f);
        fill.attenuation = glm::vec3(1.0f, 0.04f, 0.001f);

        rim.point = false;
        rim.azimuthDeg = 215.0f;
        rim.elevationDeg = 28.0f;
        rim.intensity = 0.65f;
        rim.color = glm::vec3(1.0f, 0.86f, 0.72f);
    }
};
