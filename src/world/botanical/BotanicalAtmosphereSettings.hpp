#pragma once

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Procedural forest atmosphere/volumetric fog configuration. Consumes existing
// weather/climate state (rain, humidity, cloud, time, season) rather than
// simulating weather; spatial density is evaluated from world position and
// existing terrain/canopy context.
struct BotanicalAtmosphereSettings {
    bool enabled = true;
    float density = 0.020f;          // base extinction coefficient (1/m)
    float heightFalloff = 0.14f;     // exponential height decay (1/m)
    float groundMist = 0.35f;        // low-lying mist contribution [0,1]
    float valleyFog = 0.18f;         // terrain-low accumulation [0,1]
    float valleyHeight = 18.0f;      // metres above local terrain base
    float spatialScale = 0.035f;     // 1/m lateral fog-pocket scale
    float temporalScale = 0.035f;    // animation speed of density bounds
    float hazeDensity = 0.0008f;     // long-range haze (1/m)
    float scatteringStrength = 0.65f;
    float anisotropy = 0.55f;        // HG g [-0.9,0.9]
    float shaftStrength = 0.55f;     // god-ray intensity
    float particleDensity = 0.30f;
    float canopyAttenuation = 0.55f; // dense canopy reduces ground fog
    float forestEdgeBoost = 0.35f;
    float moistureBoost = 0.65f;
    float rainBoost = 0.45f;
    float timeOfDay = 8.5f;          // hours [0,24)
    float cloudCover = 0.25f;
    float rain = 0.0f;
    float humidity = 0.55f;
    float seasonProgress = 0.35f;
    float sunElevationDeg = 25.0f;
    float sunAzimuthDeg = 110.0f;
    glm::vec3 sunColor{1.0f, 0.82f, 0.56f};
    glm::vec3 fogColor{0.62f, 0.68f, 0.72f};

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
