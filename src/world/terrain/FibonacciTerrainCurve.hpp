#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// One immutable curve of the Fibonacci terrain network. A curve is described
// by its analytic centerline C(t) = origin + direction*length*t +
// normal*curvature*(sin(2*pi*frequency*t + phase) - sin(phase)) plus a sampled
// polyline for fast segment-distance queries. Children store their parent
// curve index and begin at the parent's branch point.
struct FibonacciTerrainCurve {
    glm::vec2 origin{0.0f};
    glm::vec2 direction{1.0f, 0.0f};
    glm::vec2 normal{0.0f, 1.0f};
    float length = 0.0f;
    float width = 0.0f;
    float amplitude = 0.0f;
    // Lateral sine amplitude in metres (derived from curvatureStrength*length).
    float curvature = 0.0f;
    // Curvature cycles across t in [0,1].
    float curvatureFrequency = 0.0f;
    float phase = 0.0f;
    // Deterministic per-curve seed used for branch phases/variation.
    std::uint32_t seed = 0;
    int level = 0;
    int parent = -1;
    // Sampled centerline (curveDetailLevel + 1 points).
    std::vector<glm::vec2> points;
    // Conservative influence AABB: centerline AABB inflated by
    // influenceRadius. Spatial bins are populated from this rectangle.
    glm::vec2 boundsMin{0.0f};
    glm::vec2 boundsMax{0.0f};
    float influenceRadius = 0.0f;

    glm::vec2 positionAt(float t) const;
    glm::vec2 tangentAt(float t) const;

    // Minimum distance from (x, z) to the analytic centerline. Uses the
    // stored polyline for a coarse closest-segment estimate followed by local
    // Newton refinement. If outT is non-null it receives the closest curve
    // parameter in [0,1].
    float distanceTo(float x, float z, float* outT = nullptr) const;
};
