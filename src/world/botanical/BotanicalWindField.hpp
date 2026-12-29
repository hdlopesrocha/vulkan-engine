#pragma once

#include "src/world/botanical/BotanicalWindSample.hpp"
#include "src/world/botanical/BotanicalWindSettings.hpp"

// Deterministic world-space coherent wind field. Nearby samples share gust
// fronts and smooth turbulence; evaluation is a pure function of world
// coordinates/time (chunk order independent, boundary-continuous).
class BotanicalWindField {
public:
    static BotanicalWindSample sample(float x, float z, float time,
                                      const BotanicalWindSettings& settings,
                                      float extraCanopyCoverage = 0.0f,
                                      float terrainShelter = 0.0f);
    static BotanicalWindSample sampleAt(const glm::vec3& position, float time,
                                        const BotanicalWindSettings& settings,
                                        float extraCanopyCoverage = 0.0f);
};
