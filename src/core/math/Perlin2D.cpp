#include "src/core/math/Perlin2D.hpp"

#include <cmath>

#include <glm/glm.hpp>

float Perlin2D::fade(float t) {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

float Perlin2D::hash12(const glm::vec2& p) {
    glm::vec3 p3 = glm::fract(glm::vec3(p.x, p.y, p.x) * 0.1031f);
    p3 += glm::vec3(glm::dot(p3, glm::vec3(p3.y, p3.z, p3.x) + 33.33f));
    return glm::fract((p3.x + p3.y) * p3.z);
}

glm::vec2 Perlin2D::grad2(const glm::vec2& ip) {
    static const glm::vec2 kGrads[8] = {
        { 1.0f, 0.0f },
        { 0.70710678f, 0.70710678f },
        { 0.0f, 1.0f },
        { -0.70710678f, 0.70710678f },
        { -1.0f, 0.0f },
        { -0.70710678f, -0.70710678f },
        { 0.0f, -1.0f },
        { 0.70710678f, -0.70710678f },
    };
    const int idx = int(hash12(ip) * 8.0f) & 7;
    return kGrads[idx];
}

float Perlin2D::sample(const glm::vec2& p) {
    glm::vec2 i = glm::floor(p);
    glm::vec2 f = glm::fract(p);
    glm::vec2 u = glm::vec2(fade(f.x), fade(f.y));

    const float n00 = glm::dot(grad2(i + glm::vec2(0.0f, 0.0f)), f - glm::vec2(0.0f, 0.0f));
    const float n10 = glm::dot(grad2(i + glm::vec2(1.0f, 0.0f)), f - glm::vec2(1.0f, 0.0f));
    const float n01 = glm::dot(grad2(i + glm::vec2(0.0f, 1.0f)), f - glm::vec2(0.0f, 1.0f));
    const float n11 = glm::dot(grad2(i + glm::vec2(1.0f, 1.0f)), f - glm::vec2(1.0f, 1.0f));

    const float nx0 = glm::mix(n00, n10, u.x);
    const float nx1 = glm::mix(n01, n11, u.x);
    return glm::mix(nx0, nx1, u.y);
}
