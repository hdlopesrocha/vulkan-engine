#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// Lightweight deterministic terrain/soil query seam for root growth. World
// integration can fill the same fields from existing terrain/SDF/soil fields;
// the procedural generator samples height, slope, soil depth, resistance,
// moisture and solid obstacles through this class without duplicating terrain.
class BotanicalRootTerrain {
public:
    float baseHeight = 0.0f;
    float slopeX = 0.0f;
    float slopeZ = 0.0f;
    float heightNoiseAmplitude = 0.0f;
    float heightNoiseFrequency = 0.25f;
    std::uint32_t seed = 1u;

    float baseSoilDepth = 1.4f;
    float soilDepthVariance = 0.25f;
    float baseResistance = 0.30f;
    float rockFraction = 0.08f;
    float resistanceDepthGain = 0.35f;

    float baseMoisture = 0.45f;
    float moistureGradientX = 0.0f;
    float moistureGradientZ = 0.0f;
    float waterTableDepth = 2.6f;

    // xyz = obstacle centre, w = radius. Obstacles represent rocks/foundations
    // that roots must avoid rather than grow through.
    std::vector<glm::vec4> obstacles;

    float heightAt(float x, float z) const;
    glm::vec3 normalAt(float x, float z) const;
    float soilDepthAt(float x, float z) const;
    float resistanceAt(float x, float z, float depth) const;
    float moistureAt(float x, float z, float depth) const;
    bool isInsideObstacle(const glm::vec3& point) const;
    bool isBlocked(const glm::vec3& point) const;
    // Convenience sea-level-like reference for surface roots.
    float surfaceOffsetAt(float x, float z) const { return heightAt(x, z); }
};
