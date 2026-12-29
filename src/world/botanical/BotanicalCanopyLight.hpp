#pragma once

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalCanopyLightResult.hpp"

// Layered canopy light distribution model used by tree leaves, understory and
// ground cover. Uses bounded analytical approximations (no path tracing):
// directional interception, gaps, diffuse ambient, understory/ground shading,
// wind-driven light flecks and seasonal density response.
class BotanicalCanopyLight {
public:
    static BotanicalCanopyLightResult evaluate(
        float canopyCoverage, float canopyDensity, float leafThickness,
        float shadeTolerance, float sunElevationDeg, float cloudCover,
        float seasonalDensity, float windTime, float windStrength = 0.3f);
    static float leafTransmissionFactor(float leafThickness, float translucency,
                                        float wetness);
};
