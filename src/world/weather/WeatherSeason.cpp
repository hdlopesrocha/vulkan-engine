#include "src/world/weather/WeatherSeason.hpp"

#include <glm/glm.hpp>

namespace weather {

State builtInSeasonState(Season value) {
    State s;
    // Shared defaults come from State (they reproduce the engine's original
    // sky/cloud/water look). Only the season identity is overridden here, so
    // adjusting a season is a matter of editing the fields below.
    switch (value) {
    case Season::Spring:
        s.sunColor = glm::vec3(1.00f, 0.95f, 0.86f);
        s.sunIntensity = 1.00f;
        s.skyHorizon = glm::vec3(0.66f, 0.76f, 0.89f);
        s.skyZenith = glm::vec3(0.10f, 0.24f, 0.49f);
        s.skyWarmth = 0.15f;
        s.skyExponent = 1.05f;
        s.sunFlare = 1.00f;
        s.night.horizon = glm::vec3(0.025f, 0.045f, 0.075f);
        s.night.zenith = glm::vec3(0.0f, 0.025f, 0.09f);
        s.stars.intensity = 0.45f;
        s.cloudTint = glm::vec3(1.00f, 1.00f, 0.99f);
        s.fogColor = glm::vec3(0.66f, 0.74f, 0.84f);
        s.fogDensity = 5.0e-5f;
        s.fogDistanceDensity = 2.5e-6f;
        s.waterTint = glm::vec3(1.04f, 1.10f, 1.02f);
        s.causticTint = glm::vec3(0.95f, 1.00f, 0.98f);
        s.waterReflectionScale = 1.00f;
        s.windAmplitude = 14.0f;
        s.windSpeed = 0.80f;
        // Spring: valley rain, residual snow only on the highest/coldest faces.
        s.snow.enabled = true;
        s.snow.amount = 0.25f;
        s.snow.temperatureC = 8.0f;
        s.snow.maxHeight = 0.8f;
        s.foliageTint = glm::vec3(0.32f, 0.62f, 0.20f);
        s.foliageTintStrength = 0.30f;
        break;
    case Season::Summer:
        // The engine's original defaults, kept bit-identical so enabling the
        // weather system on a fresh scene changes nothing until a different
        // season/preset/time is selected.
        s.sunColor = glm::vec3(1.00f, 1.00f, 0.90f);
        s.sunIntensity = 1.00f;
        s.skyHorizon = glm::vec3(0.60f, 0.70f, 0.90f);
        s.skyZenith = glm::vec3(0.05f, 0.15f, 0.40f);
        s.skyWarmth = 0.00f;
        s.skyExponent = 1.00f;
        s.sunFlare = 1.00f;
        s.night.horizon = glm::vec3(0.02f, 0.03f, 0.06f);
        s.night.zenith = glm::vec3(0.0f, 0.02f, 0.08f);
        s.stars.intensity = 0.50f;
        s.cloudTint = glm::vec3(1.0f);
        s.fogColor = glm::vec3(0.62f, 0.70f, 0.82f);
        s.fogDensity = 4.0e-5f;
        s.fogDistanceDensity = 2.0e-6f;
        s.waterTint = glm::vec3(1.0f);
        s.causticTint = glm::vec3(1.0f);
        s.waterReflectionScale = 1.0f;
        s.windAmplitude = 16.0f;
        s.windSpeed = 0.75f;
        // Summer: the original snow-free look (the Snow preset can override).
        s.snow.enabled = false;
        s.snow.amount = 0.0f;
        s.snow.temperatureC = 22.0f;
        s.snow.maxHeight = 1.2f;
        s.foliageTint = glm::vec3(0.25f, 0.48f, 0.14f);
        s.foliageTintStrength = 0.0f;
        break;
    case Season::Autumn:
        s.sunColor = glm::vec3(1.00f, 0.82f, 0.58f);
        s.sunIntensity = 0.95f;
        s.skyHorizon = glm::vec3(0.78f, 0.63f, 0.46f);
        s.skyZenith = glm::vec3(0.14f, 0.26f, 0.45f);
        s.skyWarmth = 0.35f;
        s.skyExponent = 1.15f;
        s.sunFlare = 1.10f;
        s.night.horizon = glm::vec3(0.045f, 0.035f, 0.030f);
        s.night.zenith = glm::vec3(0.005f, 0.020f, 0.050f);
        s.night.intensity = 0.95f;
        s.stars.intensity = 0.60f;
        s.stars.mapIntensity = 1.05f;
        s.moon.tint = glm::vec3(1.00f, 0.96f, 0.90f);
        s.cloudTint = glm::vec3(1.00f, 0.94f, 0.84f);
        s.cloudExposure = 0.98f;
        s.fogColor = glm::vec3(0.72f, 0.62f, 0.52f);
        s.fogDensity = 7.0e-5f;
        s.fogDistanceDensity = 3.0e-6f;
        s.waterTint = glm::vec3(1.12f, 0.90f, 0.72f);
        s.causticTint = glm::vec3(1.00f, 0.86f, 0.62f);
        s.waterReflectionScale = 0.95f;
        s.windAmplitude = 18.0f;
        s.windSpeed = 0.90f;
        // Autumn: patchy snow on high/cold ground and north faces.
        s.snow.enabled = true;
        s.snow.amount = 0.50f;
        s.snow.temperatureC = 5.0f;
        s.snow.maxHeight = 1.2f;
        s.foliageTint = glm::vec3(0.62f, 0.27f, 0.06f);
        s.foliageTintStrength = 0.85f;
        break;
    case Season::Winter:
        s.sunColor = glm::vec3(0.82f, 0.90f, 1.00f);
        s.sunIntensity = 0.72f;
        s.skyHorizon = glm::vec3(0.72f, 0.78f, 0.89f);
        s.skyZenith = glm::vec3(0.18f, 0.30f, 0.53f);
        s.skyWarmth = 0.05f;
        s.skyExponent = 1.20f;
        s.sunFlare = 0.85f;
        s.night.horizon = glm::vec3(0.028f, 0.045f, 0.090f);
        s.night.zenith = glm::vec3(0.0f, 0.02f, 0.06f);
        s.night.intensity = 1.00f;
        s.stars.intensity = 0.80f;
        s.stars.mapIntensity = 1.15f;
        s.moon.brightness = 1.20f;
        s.moon.tint = glm::vec3(0.90f, 0.95f, 1.00f);
        // Winter is the aurora season: author it on here only. Every other
        // season leaves the default (disabled), so Summer stays bit-identical.
        s.aurora.enabled = true;
        s.aurora.intensity = 1.0f;
        s.cloudTint = glm::vec3(0.88f, 0.93f, 1.00f);
        s.cloudExposure = 0.95f;
        s.fogColor = glm::vec3(0.78f, 0.82f, 0.89f);
        s.fogDensity = 9.0e-5f;
        s.fogDistanceDensity = 4.0e-6f;
        s.waterTint = glm::vec3(0.88f, 0.66f, 0.60f);
        s.causticTint = glm::vec3(0.80f, 0.90f, 1.00f);
        s.waterReflectionScale = 1.10f;
        s.windAmplitude = 20.0f;
        s.windSpeed = 1.00f;
        // Winter: full snow cover down to the valleys, deepest accumulation.
        s.snow.enabled = true;
        s.snow.amount = 1.00f;
        s.snow.temperatureC = -8.0f;
        s.snow.maxHeight = 2.0f;
        s.foliageTint = glm::vec3(0.34f, 0.33f, 0.27f);
        s.foliageTintStrength = 0.60f;
        break;
    case Season::Count:
        break;
    }
    return s;
}

} // namespace weather
