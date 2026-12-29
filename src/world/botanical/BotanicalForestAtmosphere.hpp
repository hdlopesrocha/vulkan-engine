#pragma once

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalAtmosphereSample.hpp"
#include "src/world/botanical/BotanicalAtmosphereSettings.hpp"

// Procedural forest fog, haze and sunlight-shaft model. Deterministic world-
// space density field coupled to terrain height, canopy cover, moisture/water
// proximity, wind/time and existing weather settings. Represents the CPU
// reference for a froxel/ray-marched GPU pass.
class BotanicalForestAtmosphere {
public:
    static void applyWeather(BotanicalAtmosphereSettings& settings, float rain,
                             float cloudCover, float humidity, float windSpeed,
                             float timeOfDay, float seasonProgress);
    static float densityAt(const BotanicalAtmosphereSettings& settings,
                           const glm::vec3& worldPosition,
                           float terrainHeight, float canopyCoverage,
                           float canopyDensity, float waterProximity,
                           float time);
    static float shaftStrengthAt(const BotanicalAtmosphereSettings& settings,
                                 const glm::vec3& worldPosition,
                                 float canopyCoverage, float canopyDensity,
                                 float sunVisibility, float time);
    static BotanicalAtmosphereSample sample(
        const BotanicalAtmosphereSettings& settings,
        const glm::vec3& worldPosition, const glm::vec3& cameraPosition,
        float terrainHeight, float canopyCoverage, float canopyDensity,
        float waterProximity, float time, float sunVisibility = 1.0f);
    static float integrateOpticalDepth(
        const BotanicalAtmosphereSettings& settings,
        const glm::vec3& cameraPosition, const glm::vec3& targetPosition,
        float terrainHeight, float canopyCoverage, float canopyDensity,
        float waterProximity, float time, int steps = 8);
};
