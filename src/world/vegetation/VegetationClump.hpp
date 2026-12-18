#pragma once

#include <cmath>
#include <glm/glm.hpp>

// Deterministic world-space vegetation clumping field. The same formula is
// mirrored in shaders/includes/vegetation/VegetationClump.glsl for the
// VegetationClump debug view; placement itself runs on the CPU in
// src/app/VegetationSampler.cpp. The field depends only on world position, so
// scoped/full table rebuilds and chunk boundaries stay coherent without
// storing per-chunk state.
namespace vegetation {

inline float clumpSmoothstep(float e0, float e1, float x) {
    const float t = std::fmin(std::fmax((x - e0) / (e1 - e0), 0.0f), 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float clumpAt(float x, float y, float z) {
    const float n =
        0.42f * std::sin(x * 0.071f + 1.7f) * std::sin(z * 0.083f + 0.4f) +
        0.28f * std::sin(x * 0.173f - z * 0.117f + y * 0.041f + 2.1f) +
        0.18f * std::sin(z * 0.310f + x * 0.230f + 0.8f) +
        0.12f * std::sin((x + z) * 0.510f + y * 0.093f + 4.3f);
    return 0.55f + 0.45f * clumpSmoothstep(-0.35f, 0.55f, n);
}

inline float clumpAt(const glm::vec3& p) {
    return clumpAt(p.x, p.y, p.z);
}

} // namespace vegetation
