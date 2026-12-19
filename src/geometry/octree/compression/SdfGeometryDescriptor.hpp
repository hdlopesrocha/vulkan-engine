#pragma once

#include <glm/glm.hpp>
#include <array>
#include <cstdint>

#include "src/geometry/octree/compression/SdfVolume.hpp"

// Compact geometric descriptor used to bucket Symbol Dictionary candidates.
// It is only a filter; full normalized geometry verification always follows.
struct SdfGeometryDescriptor {
    float occupancy = 0.0f;
    float zeroLevelFraction = 0.0f;
    float surfaceArea = 0.0f;
    float gradientMean = 0.0f;
    float gradientVariance = 0.0f;
    float curvatureEstimate = 0.0f;
    glm::vec3 centroid{0.0f};
    glm::vec3 proportions{0.0f};
    std::array<float, 6> orientationHistogram{};
    std::array<float, 8> octantOccupancy{};
    std::array<float, 32> values{};
    uint64_t signature = 0u;

    static SdfGeometryDescriptor compute(const SdfVolume& volume);
    void bucket(float tolerance, int32_t& b0, int32_t& b1, int32_t& b2) const;
    static uint64_t packBucket(int32_t b0, int32_t b1, int32_t b2);
    float distance(const SdfGeometryDescriptor& other) const;
};
