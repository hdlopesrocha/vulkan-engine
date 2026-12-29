#include "src/world/botanical/BotanicalRootTerrain.hpp"

#include <algorithm>
#include <cmath>

namespace {

float hash01(float x, float z, std::uint32_t seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x * 127.1f + z * 311.7f) +
                      seed * 2654435761u;
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    h *= 0x846ca68bu;
    h ^= h >> 16u;
    return static_cast<float>(h & 0x00ffffffu) / 16777216.0f;
}

float valueNoise(float x, float z, std::uint32_t seed) {
    const float fx = std::floor(x);
    const float fz = std::floor(z);
    const float tx = x - fx;
    const float tz = z - fz;
    const float ux = tx * tx * (3.0f - 2.0f * tx);
    const float uz = tz * tz * (3.0f - 2.0f * tz);
    const float a = hash01(fx, fz, seed);
    const float b = hash01(fx + 1.0f, fz, seed);
    const float c = hash01(fx, fz + 1.0f, seed);
    const float d = hash01(fx + 1.0f, fz + 1.0f, seed);
    return a + (b - a) * ux + (c - a) * uz + (a - b - c + d) * ux * uz;
}

} // namespace

float BotanicalRootTerrain::heightAt(float x, float z) const {
    const float n = heightNoiseAmplitude > 0.0f
                        ? (valueNoise(x * heightNoiseFrequency,
                                      z * heightNoiseFrequency, seed) - 0.5f) *
                              2.0f * heightNoiseAmplitude
                        : 0.0f;
    return baseHeight + slopeX * x + slopeZ * z + n;
}

glm::vec3 BotanicalRootTerrain::normalAt(float x, float z) const {
    const float e = 0.05f;
    const float dx = (heightAt(x + e, z) - heightAt(x - e, z)) / (2.0f * e);
    const float dz = (heightAt(x, z + e) - heightAt(x, z - e)) / (2.0f * e);
    const glm::vec3 n(-dx, 1.0f, -dz);
    const float l = glm::length(n);
    return l > 1e-6f ? n / l : glm::vec3(0.0f, 1.0f, 0.0f);
}

float BotanicalRootTerrain::soilDepthAt(float x, float z) const {
    const float slope = 1.0f - normalAt(x, z).y;
    const float noise = soilDepthVariance > 0.0f
                            ? (valueNoise(x * 0.35f + 4.1f, z * 0.35f - 2.7f,
                                          seed + 17u) - 0.5f) *
                                  2.0f * soilDepthVariance
                            : 0.0f;
    return std::max(0.08f, baseSoilDepth - slope * baseSoilDepth * 0.45f + noise);
}

float BotanicalRootTerrain::resistanceAt(float x, float z, float depth) const {
    const float n = valueNoise(x * 0.9f, z * 0.9f, seed + 29u) - 0.5f;
    const float soilDepth = soilDepthAt(x, z);
    const float depthTerm = resistanceDepthGain * std::max(0.0f, depth) /
                            std::max(soilDepth, 0.08f);
    return std::clamp(baseResistance + rockFraction * 0.8f + n * 0.18f +
                          depthTerm,
                      0.0f, 2.5f);
}

float BotanicalRootTerrain::moistureAt(float x, float z, float depth) const {
    const float lateral = moistureGradientX * x + moistureGradientZ * z;
    const float horizontalNoise =
        (valueNoise(x * 0.22f - 3.4f, z * 0.22f + 8.2f, seed + 43u) - 0.5f) *
        0.20f;
    const float waterTableBoost =
        waterTableDepth > 0.01f
            ? 0.32f * std::clamp(1.0f - std::max(0.0f, depth) / waterTableDepth,
                                 0.0f, 1.0f)
            : 0.0f;
    return std::clamp(baseMoisture + lateral + horizontalNoise +
                          waterTableBoost,
                      0.0f, 1.0f);
}

bool BotanicalRootTerrain::isInsideObstacle(const glm::vec3& point) const {
    for (const glm::vec4& o : obstacles) {
        if (o.w <= 0.0f) continue;
        const glm::vec3 c(o.x, o.y, o.z);
        if (glm::length(point - c) < o.w) return true;
    }
    return false;
}

bool BotanicalRootTerrain::isBlocked(const glm::vec3& point) const {
    if (isInsideObstacle(point)) return true;
    const float surface = heightAt(point.x, point.z);
    const float depth = surface - point.y;
    if (depth > soilDepthAt(point.x, point.z)) return true;
    return false;
}
