#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// GPU directional-light record embedded in UniformObject (std140). The GLSL
// twin is shaders/ubo/UniformObject.glsl.
inline constexpr uint32_t kMaxDirectionalLights = 4;

struct alignas(16) DirectionalLightUniform {
    // xyz = normalized direction FROM the light toward the scene,
    // w = enabled (already filtered by the host, kept for debugging).
    glm::vec4 directionEnabled{0.0f};
    // rgb = colour * intensity, w = castShadows.
    glm::vec4 colorShadow{0.0f};
    // x = intensity, yzw reserved.
    glm::vec4 params{0.0f};
};
static_assert(sizeof(DirectionalLightUniform) == 48,
              "DirectionalLightUniform must be 48 bytes (std140)");
