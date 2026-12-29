#pragma once

#include <glm/glm.hpp>

// Sample of procedural forest atmosphere at one world point/view.
struct BotanicalAtmosphereSample {
    float density = 0.0f;          // extinction (1/m)
    float opticalDepth = 0.0f;     // to camera (unitless)
    float transmittance = 1.0f;    // exp(-opticalDepth)
    float mist = 0.0f;             // ground mist fraction [0,1]
    float canopyInfluence = 0.0f;  // local canopy density factor
    float shaftVisibility = 0.0f;  // sunlight shaft contribution [0,1]
    float particleDensity = 0.0f;
    glm::vec3 inScatter{0.0f};
    glm::vec3 fogColor{0.62f, 0.68f, 0.72f};
};
