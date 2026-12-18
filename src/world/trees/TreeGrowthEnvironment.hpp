#pragma once

#include <glm/glm.hpp>

namespace tree {

// Optional environmental context for growth. Disabled by default so the legacy
// deterministic tree sequence is unchanged. All fields are plain values and
// can be snapshotted with TreeParameters.
struct TreeGrowthEnvironment {
    bool enabled = false;

    // Light field: directional sun + spatial variation in direction and
    // availability. The generator attenuates it with local canopy occupancy.
    glm::vec3 lightDirection{0.35f, 0.86f, 0.36f};
    float lightIntensity = 1.0f;
    float lightVariation = 0.25f;
    float lightSeed = 0.0f;

    // Long-term wind adaptation (separate from GPU animation).
    glm::vec3 windDirection{1.0f, 0.0f, 0.0f};
    float windIntensity = 0.0f;
    float windVariation = 0.15f;

    float moisture = 0.5f;
    float soilQuality = 0.5f;
    float availableSpace = 1.0f;
    float neighbourDensity = 0.0f;
    glm::vec3 terrainNormal{0.0f, 1.0f, 0.0f};

    bool operator==(const TreeGrowthEnvironment&) const = default;

    // Sampled spatial light/wind directions and environment vigor. These use
    // the existing CPU gradient Perlin field (WindFieldCpu) rather than a
    // constant vector.
    glm::vec3 sampleLight(const glm::vec3& p) const;
    glm::vec3 sampleWind(const glm::vec3& p) const;
    float sampleVigor(const glm::vec3& p) const;
};

} // namespace tree
