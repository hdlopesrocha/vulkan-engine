#pragma once

#include <glm/glm.hpp>

// GPU mirror of the SDF-relevant part of CompositePrimitive. Field packing
// follows shaders/includes/brush/BrushSdf.glsl's brushPrimitiveAt contract so
// the existing primitive evaluation can be reused verbatim: params0 holds the
// per-sdfType primitive parameters (capsule A/radius, torus radii, tapered
// radii, or for sdfType 12 prism x = sides, y = circumradius, z = half depth
// along local Z, w unused).
struct CompositePrimitiveGpu {
    glm::vec4 translate = glm::vec4(0.0f);
    glm::vec4 scale = glm::vec4(1.0f);
    glm::vec4 rotation = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    glm::vec4 params0 = glm::vec4(0.0f); // primitive params (see above)
    glm::vec4 params1 = glm::vec4(0.0f); // capsule B / r2
    glm::vec4 effect0 = glm::vec4(0.0f);
    glm::vec4 effect1 = glm::vec4(0.0f);
    glm::vec4 sweepStart = glm::vec4(0.0f);
    glm::uvec4 flags = glm::uvec4(0u); // x sdfType, y effect+1, z material, w sweep
    glm::vec4 bevel = glm::vec4(0.0f); // x = sampling-scale edge bevel
};

static_assert(sizeof(CompositePrimitiveGpu) == 10 * 16,
              "CompositePrimitiveGpu must match the std430 GLSL twin (10 x vec4)");
