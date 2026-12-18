#pragma once

#include <glm/glm.hpp>

// One lava/flame emitter sampled from a brush-4 chunk surface. The chunk
// vertex stream is GPU-only, so the anchor is resolved from the node's SDF
// crossing on the CPU during the build (position + normal only); SdfRenderer
// derives the flame scale/seed from its lava config.
struct LavaAnchor {
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f);
    float seed = 0.0f;
};
