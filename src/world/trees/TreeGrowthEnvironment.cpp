#include "src/world/trees/TreeGrowthEnvironment.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/math/WindFieldCpu.hpp"

namespace tree {
namespace {

float safeNormalizeComponent(float v) {
    return std::isfinite(v) ? v : 0.0f;
}

glm::vec3 normalizedOr(const glm::vec3& v, const glm::vec3& fallback) {
    const float len2 = glm::dot(v, v);
    if (!(len2 > 1.0e-12f) || !std::isfinite(len2)) return fallback;
    return v / std::sqrt(len2);
}

float scalarPerlin(const glm::vec3& p) {
    return std::clamp(WindFieldCpu::perlinNoise3D(p), -1.0f, 1.0f);
}

} // namespace

glm::vec3 TreeGrowthEnvironment::sampleLight(const glm::vec3& p) const {
    if (!enabled) return glm::vec3(0.0f);
    const glm::vec3 base = normalizedOr(lightDirection, glm::vec3(0.0f, 1.0f, 0.0f));
    const float s = lightSeed * 13.71f;
    const glm::vec3 q = p * 1.7f + glm::vec3(s, s * 0.37f, -s * 0.61f);
    const float nx = scalarPerlin(q + glm::vec3(4.3f, 1.7f, 8.1f));
    const float ny = scalarPerlin(q + glm::vec3(-7.9f, 3.1f, 2.4f));
    const float nz = scalarPerlin(q + glm::vec3(1.3f, -5.7f, 6.9f));
    // Spatial variation around the key direction, biased slightly outward and
    // upward so a crown's exterior samples read more open than its core.
    const glm::vec3 gradient = glm::vec3(p.x, 0.35f * p.y, p.z);
    glm::vec3 d = base + glm::vec3(nx, ny, nz) * lightVariation +
                  normalizedOr(gradient, glm::vec3(0.0f)) * (0.15f * lightVariation);
    d = normalizedOr(d, base);
    const float variation = 1.0f + 0.25f * lightVariation * scalarPerlin(q * 0.5f);
    return d * std::max(lightIntensity, 0.0f) * std::max(variation, 0.0f);
}

glm::vec3 TreeGrowthEnvironment::sampleWind(const glm::vec3& p) const {
    if (!enabled || windIntensity <= 0.0f) return glm::vec3(0.0f);
    const glm::vec3 base = normalizedOr(windDirection, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::vec3 q = p * 1.3f + glm::vec3(3.7f, -1.9f, 5.3f);
    const float n1 = scalarPerlin(q);
    const float n2 = scalarPerlin(q + glm::vec3(7.1f, 2.3f, -4.8f));
    const glm::vec3 lateral = normalizedOr(glm::cross(base, glm::vec3(0.0f, 1.0f, 0.0f)),
                                           glm::vec3(1.0f, 0.0f, 0.0f));
    glm::vec3 d = base + lateral * (n1 * windVariation) +
                  glm::vec3(0.0f, 1.0f, 0.0f) * (n2 * windVariation * 0.5f);
    d = normalizedOr(d, base);
    return d * windIntensity;
}

float TreeGrowthEnvironment::sampleVigor(const glm::vec3& p) const {
    if (!enabled) return 1.0f;
    const float moistureValue =
        std::clamp(safeNormalizeComponent(moisture), 0.0f, 1.0f);
    const float soil = std::clamp(safeNormalizeComponent(soilQuality), 0.0f, 1.0f);
    const float space = std::clamp(safeNormalizeComponent(availableSpace), 0.0f, 1.0f);
    const glm::vec3 n = normalizedOr(terrainNormal, glm::vec3(0.0f, 1.0f, 0.0f));
    const float slope = std::clamp(glm::dot(n, glm::vec3(0.0f, 1.0f, 0.0f)), 0.0f, 1.0f);
    const float spatial = 0.85f + 0.15f * scalarPerlin(p * 2.1f + glm::vec3(lightSeed));
    const float neighbour = 1.0f / (1.0f + std::max(neighbourDensity, 0.0f));
    return std::max(0.0f, (0.35f + 0.65f * (0.4f * moistureValue + 0.3f * soil +
                                            0.2f * space + 0.1f * slope)) *
                              spatial * neighbour);
}

} // namespace tree
