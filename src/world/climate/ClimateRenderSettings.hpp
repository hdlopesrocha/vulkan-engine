#pragma once

#include <glm/glm.hpp>

// Compact per-frame climate parameters packed into the existing SkyUniform
// block for the dynamic snow/wetness material path. This is a shading/SDF
// modulation of the existing snow shell and wet-material response, not a new
// material renderer. Disabled leaves all previous shading exact.
struct ClimateRenderSettings {
    bool enabled = false;
    glm::vec2 prevailingWindXZ{0.0f, 1.0f};
    float snowAccumulationScale = 1.0f;
    float snowMeltScale = 1.0f;
    float snowlineOffsetMeters = 0.0f;
    // Absolute sea/reference-altitude snow temperature derived from the
    // climate config + season/weather query so the visual snowline matches the
    // spatial climate model instead of the weather palette's global default.
    float snowTemperatureC = 0.0f;
    float snowReferenceAltitudeMeters = 0.0f;
    float precipitationScale = 1.0f;
    float orographicStrength = 0.0f;
    float rainShadowStrength = 0.0f;
    float solarExposureStrength = 0.0f;
    glm::vec3 sunDirectionToSun{0.0f, 1.0f, 0.0f};
    float ambientWetness = 0.0f;
    float relativeHumidity = 0.5f;
    float moistureAvailability = 0.5f;
    float cloudCoverage = 0.5f;
    float meanTemperatureC = 12.0f;
    float meanSnowlineMeters = 0.0f;
    float meanSnowCoverage = 0.0f;
    float meanRainShadow = 0.0f;
};
