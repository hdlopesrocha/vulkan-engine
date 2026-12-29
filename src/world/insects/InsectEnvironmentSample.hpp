#pragma once

#include <glm/glm.hpp>

struct InsectEnvironmentSample {
    bool valid = false;
    float elevationMeters = 0.0f;
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float slope = 0.0f;
    float temperatureC = 12.0f;
    float moisture = 0.5f;
    float precipitationMmPerYear = 800.0f;
    float windExposure = 0.3f;
    float snowCoverage = 0.0f;
    float floodSusceptibility = 0.0f;
    float waterProximity = 0.0f;
    float wetland = 0.0f;
    float season = 0.5f;
    float dayPhase = 0.5f;
    float floweringPotential = 0.0f;
    float habitatSuitability = 0.5f;
    bool ecologyAvailable = false;
    bool climateAvailable = false;
};
