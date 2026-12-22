#include "src/core/math/MatrixSphereMath.hpp"

#include <algorithm>
#include <cmath>

float MatrixSphereMath::sdf(const glm::vec3& p, const glm::vec3& center,
                            float radius) {
    return glm::length(p - center) - radius;
}

bool MatrixSphereMath::intersect(const glm::vec3& origin, const glm::vec3& dir,
                                 const glm::vec3& center, float radius,
                                 float& tNear, float& tFar) {
    const glm::vec3 oc = origin - center;
    const float b = glm::dot(oc, dir);
    const float c = glm::dot(oc, oc) - radius * radius;
    const float disc = b * b - c;
    if (disc < 0.0f) {
        tNear = 0.0f;
        tFar = 0.0f;
        return false;
    }
    const float root = std::sqrt(std::max(disc, 0.0f));
    tNear = -b - root;
    tFar = -b + root;
    return true;
}

float MatrixSphereMath::wrap(float value, float halfExtent) {
    const float h = std::max(halfExtent, 1.0e-6f);
    const float period = 2.0f * h;
    float w = std::fmod(value + h, period);
    if (w < 0.0f) w += period;
    return w - h;
}

float MatrixSphereMath::fresnel(float f0, float cosTheta) {
    const float c = std::clamp(cosTheta, 0.0f, 1.0f);
    const float p = 1.0f - c;
    const float p2 = p * p;
    return f0 + (1.0f - f0) * p2 * p2 * p;
}

bool MatrixSphereMath::projectToScreen(const glm::mat4& viewProjection,
                                       const glm::vec3& world,
                                       glm::vec2& outUv, float* outDepth) {
    const glm::vec4 clip = viewProjection * glm::vec4(world, 1.0f);
    if (clip.w <= 1.0e-6f) return false;
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    outUv = glm::vec2(ndc.x * 0.5f + 0.5f, ndc.y * 0.5f + 0.5f);
    if (outDepth) *outDepth = ndc.z;
    return true;
}

bool MatrixSphereMath::projectSphereSource(const glm::mat4& viewProjection,
                                           const glm::vec3& center,
                                           float radius, glm::vec2& outUv,
                                           float& outScreenRadius,
                                           float& outDepth) {
    const glm::vec4 clip = viewProjection * glm::vec4(center, 1.0f);
    if (clip.w <= 1.0e-6f) return false;
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    outUv = glm::vec2(ndc.x * 0.5f + 0.5f, ndc.y * 0.5f + 0.5f);
    outDepth = ndc.z;
    outScreenRadius = radius * std::abs(viewProjection[1][1]) /
                      std::max(clip.w, 1.0e-4f) * 0.5f;
    return true;
}

glm::vec2 MatrixSphereMath::lensFlareGhostPosition(const glm::vec2& sourceUv,
                                                   int index, int count) {
    if (count <= 0) return sourceUv;
    const float t = static_cast<float>(index + 1) /
                    static_cast<float>(count + 1);
    const glm::vec2 centre(0.5f, 0.5f);
    const glm::vec2 mirrored = 2.0f * centre - sourceUv;
    return glm::mix(sourceUv, mirrored, t);
}

float MatrixSphereMath::lensFlareEnergy(float sourceMask, float threshold) {
    const float t = std::clamp(threshold, 0.0f, 0.999f);
    return std::max(sourceMask - t, 0.0f) / std::max(1.0f - t, 1.0e-3f);
}

float MatrixSphereMath::sphereImageHeightFraction(float radius, float distance,
                                                  float fovDegrees) {
    const float halfFov = glm::radians(std::clamp(fovDegrees, 1.0f, 179.0f)) * 0.5f;
    const float tanHalf = std::max(std::tan(halfFov), 1.0e-4f);
    return radius / std::max(distance * tanHalf, 1.0e-4f);
}
