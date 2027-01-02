#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/planetary/EarthAtmosphereOverrides.hpp"
#include "src/world/planetary/EarthCloudLayerParameters.hpp"
#include "src/world/planetary/EarthWeatherProfile.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/CloudDynamicsSettings.hpp"

struct CloudSettings;

// Renderer-ready, deterministic Earth atmosphere + volumetric cloud frame
// state. Built from the live WeatherSystem-authored AtmosphereSettings and
// CloudSettings plus optional Animation Lab overrides; contains only scalar
// physical parameters (no cloud volume, GPU buffer or baked texture).
struct EarthAtmosphereFrame {
    double planetRadiusMeters = 6371000.0;
    double atmosphereTopAltitudeMeters = 100000.0;
    float rayleighScaleHeightMeters = 8000.0f;
    float mieScaleHeightMeters = 1200.0f;
    float ozoneCenterAltitudeMeters = 25000.0f;
    float ozoneHalfWidthMeters = 15000.0f;

    // Per-metre extinction/scattering coefficients already scaled by the live
    // scattering scale, atmospheric density and visibility haze.
    glm::vec3 rayleighCoefficient{5.8e-6f, 13.5e-6f, 33.1e-6f};
    glm::vec3 mieCoefficient{4.0e-6f};
    glm::vec3 ozoneCoefficient{0.0f};
    glm::vec3 hazeCoefficient{0.0f};
    float mieAnisotropy = 0.76f;
    float multipleScattering = 0.35f;
    float skyExposure = 1.0f;
    float atmosphereDensityScale = 1.0f;
    float visibilityKm = 25.0f;
    float absorptionScale = 1.0f;
    float cloudAtmosphereAttenuation = 1.0f;

    glm::vec3 sunColor{1.0f};
    float sunIntensity = 1.0f;
    float ambientScale = 0.0f;

    bool cloudsEnabled = true;
    float cloudTimeSeconds = 0.0f;
    float cloudTimeScale = 0.02f;
    float cloudWindResponse = 3.0f;
    float cloudDensityScale = 1.0f;
    float cloudExposure = 1.0f;
    float cloudDetailStrength = 0.35f;
    float cloudShadowStrength = 0.75f;
    float cloudAmbientBoost = 0.35f;
    float cloudSilverLining = 0.6f;
    float cloudSunForwardG = 0.55f;
    float cloudMultipleScattering = 0.55f;
    float cloudInternalLightAttenuation = 1.0f;
    float cloudDensityLightingResponse = 0.5f;
    float cloudAmbientSkyContribution = 0.65f;
    float cloudMoonlightContribution = 1.0f;
    float cloudShadowOpticalDepth = 1.0f;
    float cloudShadowOverlapFloor = 0.10f;
    glm::vec3 cloudTint{1.0f};
    std::array<EarthCloudLayerParameters, 3> layers{};
    CloudDynamicsSettings dynamics{};
    EarthWeatherState weatherState = EarthWeatherState::Clear;
    EarthWeatherProfile weatherProfile{};

    // Deterministic progressive refinement budgets (fixed steps; no temporal
    // reprojection so direct seek equals playback).
    int atmosphereViewSteps = 10;
    int atmosphereSunSteps = 5;
    int cloudStepsLow = 12;
    int cloudStepsMid = 10;
    int cloudStepsHigh = 8;
    int cloudLightSteps = 2;
    int cloudOctavesFar = 3;
    int cloudOctavesNear = 4;

    uint64_t parameterHash = 0;
};

struct EarthAtmosphereBuildInputs {
    const AtmosphereSettings* atmosphere = nullptr;
    const CloudSettings* clouds = nullptr;
    const CloudDynamicsSettings* dynamics = nullptr;
    EarthAtmosphereOverrides overrides{};
    glm::vec3 sunColor{1.0f};
    float sunIntensity = 1.0f;
    float ambientStrength = 0.08f;
    float timeSeconds = 0.0f;
    double planetRadiusMeters = 0.0; // <= 0 uses the Earth reference radius
    bool cloudsEnabled = true;       // ANDed with CloudSettings::enabled
};

EarthAtmosphereFrame buildEarthAtmosphereFrame(
    const EarthAtmosphereBuildInputs& inputs);
