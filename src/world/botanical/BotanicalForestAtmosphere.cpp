#include "src/world/botanical/BotanicalForestAtmosphere.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

float fogNoise2(float x, float z, float time) {
    return 0.5f + 0.5f * (0.55f * std::sin(x * 0.7f + z * 0.31f + time * 0.21f) +
                          0.30f * std::cos(x * 0.37f - z * 0.63f - time * 0.13f) +
                          0.15f * std::sin(x * 1.3f + z * 1.1f + time * 0.31f));
}

float fogNoise3(const glm::vec3& p, float time) {
    return 0.5f + 0.5f * (0.50f * std::sin(p.x * 0.13f + p.y * 0.09f + time * 0.07f) *
                              std::cos(p.z * 0.11f - time * 0.05f) +
                          0.30f * std::sin(p.z * 0.27f + p.y * 0.21f + time * 0.11f) +
                          0.20f * std::cos(p.x * 0.41f - p.z * 0.37f + p.y * 0.17f));
}

} // namespace

void BotanicalForestAtmosphere::applyWeather(
    BotanicalAtmosphereSettings& settings, float rain, float cloudCover,
    float humidity, float windSpeed, float timeOfDay, float seasonProgress) {
    settings.rain = clamp01(rain);
    settings.cloudCover = clamp01(cloudCover);
    settings.humidity = clamp01(humidity);
    settings.timeOfDay = std::clamp(timeOfDay, 0.0f, 24.0f);
    settings.seasonProgress = clamp01(seasonProgress);
    const float rainF = clamp01(settings.rain);
    const float hum = clamp01(settings.humidity);
    settings.groundMist = clamp01(settings.groundMist * 0.4f +
                                  hum * 0.45f + rainF * 0.25f);
    settings.valleyFog = clamp01(settings.valleyFog * 0.5f + hum * 0.35f +
                                 rainF * 0.25f);
    settings.spatialScale = std::clamp(0.025f + 0.02f * hum, 0.01f, 0.09f);
    settings.temporalScale = std::clamp(0.02f + 0.03f * windSpeed, 0.0f, 0.12f);
    settings.particleDensity = clamp01(0.12f + 0.3f * hum + 0.35f * rainF);
    settings.shaftStrength = clamp01(0.65f * (1.0f - clamp01(settings.cloudCover)) *
                                     (0.65f + 0.35f * hum));
    settings.scatteringStrength = std::clamp(
        0.55f + 0.35f * hum + 0.2f * rainF, 0.1f, 1.5f);
}

float BotanicalForestAtmosphere::densityAt(
    const BotanicalAtmosphereSettings& s, const glm::vec3& worldPosition,
    float terrainHeight, float canopyCoverage, float canopyDensity,
    float waterProximity, float time) {
    if (!s.enabled || s.density <= 0.0f) return s.hazeDensity;
    const float height = std::max(0.0f, worldPosition.y - terrainHeight);
    const float heightExp = std::exp(-height * s.heightFalloff);
    const float valley = std::exp(-height / std::max(0.1f, s.valleyHeight));
    const float lateral = fogNoise2(worldPosition.x * s.spatialScale,
                                    worldPosition.z * s.spatialScale,
                                    time * s.temporalScale * 10.0f);
    const float vertical = fogNoise3(worldPosition, time * s.temporalScale);
    const float pockets = 0.35f + 0.65f * lateral * (0.65f + 0.35f * vertical);
    const float canopy = clamp01(canopyCoverage) * clamp01(canopyDensity);
    const float canopyEffect = 1.0f - s.canopyAttenuation * canopy * 0.55f;
    const float edge = 1.0f + s.forestEdgeBoost * canopy * (1.0f - canopy) * 2.0f;
    const float water = 1.0f + s.moistureBoost * clamp01(waterProximity) *
                                  0.65f;
    const float mist = s.groundMist * heightExp * (0.4f + 0.6f * pockets);
    const float lowFog = s.valleyFog * valley * (0.5f + 0.5f * pockets);
    const float baseFog = s.density * (0.35f * heightExp + 0.65f * pockets) *
                          (0.55f + 0.45f * s.humidity) *
                          (1.0f + s.rainBoost * s.rain);
    const float density = (baseFog + mist * s.density * 0.7f +
                           lowFog * s.density * 0.6f) *
                              canopyEffect * edge * water +
                          s.hazeDensity;
    return std::max(0.0f, density);
}

float BotanicalForestAtmosphere::shaftStrengthAt(
    const BotanicalAtmosphereSettings& s, const glm::vec3& worldPosition,
    float canopyCoverage, float canopyDensity, float sunVisibility,
    float time) {
    const float canopy = clamp01(canopyCoverage) * clamp01(canopyDensity);
    const float openings = 1.0f - canopy * 0.72f;
    // Shafts are strongest at forest edges/gaps and when sunlight is visible.
    const float edge = 0.55f + 0.95f * canopy * (1.0f - canopy) * 2.0f;
    const float noise = 0.55f + 0.45f * fogNoise2(
        worldPosition.x * 0.11f + time * 0.05f,
        worldPosition.z * 0.11f - time * 0.03f, 4.2f);
    return std::clamp(s.shaftStrength * clamp01(sunVisibility) * openings *
                          edge * noise,
                      0.0f, 2.0f);
}

float BotanicalForestAtmosphere::integrateOpticalDepth(
    const BotanicalAtmosphereSettings& s, const glm::vec3& cameraPosition,
    const glm::vec3& targetPosition, float terrainHeight,
    float canopyCoverage, float canopyDensity, float waterProximity,
    float time, int steps) {
    const int n = std::clamp(steps, 1, 64);
    float sum = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
        const glm::vec3 p = cameraPosition + (targetPosition - cameraPosition) * t;
        sum += densityAt(s, p, terrainHeight, canopyCoverage, canopyDensity,
                         waterProximity, time);
    }
    const float length = glm::length(targetPosition - cameraPosition);
    return sum * length / static_cast<float>(n);
}

BotanicalAtmosphereSample BotanicalForestAtmosphere::sample(
    const BotanicalAtmosphereSettings& s, const glm::vec3& worldPosition,
    const glm::vec3& cameraPosition, float terrainHeight,
    float canopyCoverage, float canopyDensity, float waterProximity,
    float time, float sunVisibility) {
    BotanicalAtmosphereSample out;
    if (!s.enabled) return out;
    out.density = densityAt(s, worldPosition, terrainHeight, canopyCoverage,
                            canopyDensity, waterProximity, time);
    out.opticalDepth = integrateOpticalDepth(
        s, cameraPosition, worldPosition, terrainHeight, canopyCoverage,
        canopyDensity, waterProximity, time);
    out.transmittance = std::exp(-out.opticalDepth);
    const float height = std::max(0.0f, worldPosition.y - terrainHeight);
    out.mist = clamp01(s.groundMist * std::exp(-height * s.heightFalloff) +
                       s.valleyFog * std::exp(-height / std::max(0.1f, s.valleyHeight)));
    out.canopyInfluence = clamp01(canopyCoverage) * clamp01(canopyDensity);
    out.shaftVisibility = shaftStrengthAt(s, worldPosition, canopyCoverage,
                                          canopyDensity, sunVisibility, time);
    out.particleDensity = clamp01(s.particleDensity * (0.4f + 0.6f * out.mist) *
                                  (1.0f + 0.3f * waterProximity));
    // Henyey-Greenstein-like phase factor using sun elevation as proxy
    // (forward scattering stronger for low sun/haze).
    const float mu = std::clamp(std::sin(glm::radians(s.sunElevationDeg)) *
                                    0.8f + 0.15f,
                                -0.9f, 0.9f);
    const float g = s.anisotropy;
    const float phase = (1.0f - g * g) /
                        std::pow(std::max(0.05f, 1.0f + g * g - 2.0f * g * mu), 1.5f) *
                        (1.0f - g * g);
    const float day = 0.25f + 0.75f * clamp01(
        std::sin(glm::radians((s.timeOfDay - 6.0f) / 12.0f * 180.0f)));
    const glm::vec3 sun = s.sunColor * (sunVisibility * phase * s.scatteringStrength *
                                        day * (0.55f + 0.45f * s.shaftStrength));
    out.inScatter = (s.fogColor * 0.35f + sun * 0.35f) * out.transmittance;
    out.fogColor = s.fogColor;
    return out;
}
