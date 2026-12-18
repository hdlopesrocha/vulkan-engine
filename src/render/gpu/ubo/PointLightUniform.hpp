#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// GPU point-light record embedded in UniformObject (std140). The GLSL twin is
// shaders/ubo/UniformObject.glsl.
inline constexpr uint32_t kMaxPointLights = 32;

struct alignas(16) PointLightUniform {
    // xyz = world-space position, w = effective range (0 = unlimited).
    glm::vec4 positionRange{0.0f};
    // rgb = colour * intensity, w = castShadows.
    glm::vec4 colorShadow{0.0f};
    // x = constant, y = linear, z = quadratic attenuation, w = enabled.
    glm::vec4 attenuation{0.0f};
};
static_assert(sizeof(PointLightUniform) == 48,
              "PointLightUniform must be 48 bytes (std140)");
