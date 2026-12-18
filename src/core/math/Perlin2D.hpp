#pragma once

#include <glm/glm.hpp>

// 2D Perlin noise, exact CPU twin of shaders/includes/noise/Perlin2D.glsl.
// Shared by terrain brush classification and vegetation placement.
class Perlin2D {
public:
    static float sample(const glm::vec2& p);

private:
    static float fade(float t);
    static float hash12(const glm::vec2& p);
    static glm::vec2 grad2(const glm::vec2& ip);
};
