#pragma once

#include <glm/glm.hpp>

#include "src/world/trees/TreeParameters.hpp"
#include "src/core/math/geometry/Transformation.hpp"

// World-space light emitted from a tree's crown center (disabled by default).
struct TreeLightEmitter {
    bool enabled = false;
    glm::vec3 position{0.0f};   // world-space crown center
    glm::vec3 color{1.0f, 0.78f, 0.45f};
    float intensity = 0.0f;     // point-light radiance multiplier
    float range = 0.0f;         // point-light cutoff (m, 0 = unlimited)
    float glow = 0.0f;          // post-process halo strength
    float glowRadius = 0.0f;    // world-space halo radius (m)
};

// Builds the world-space emitter for a tree stamped with `model`.
TreeLightEmitter treeLightEmitter(const tree::TreeParameters& params,
                                  const Transformation& model);
