#pragma once

#include <glm/glm.hpp>

// Analytic CPU mirror of the Matrix Digital Rain Sphere sphere, screen
// projection and lens-flare layout mathematics. The GPU shaders implement the
// same closed-form equations; the CPU test suite uses these helpers to verify
// geometry, containment, camera projection and deterministic optical layout.
class MatrixSphereMath {
public:
    static float sdf(const glm::vec3& p, const glm::vec3& center, float radius);

    // Ray/sphere intersection (unit direction). Returns true when the infinite
    // ray intersects the sphere; tNear/tFar are sorted with tNear <= tFar.
    static bool intersect(const glm::vec3& origin, const glm::vec3& dir,
                          const glm::vec3& center, float radius,
                          float& tNear, float& tFar);

    // Deterministic wrap into [-halfExtent, +halfExtent).
    static float wrap(float value, float halfExtent);

    static float fresnel(float f0, float cosTheta);

    // Projects a world point to screen UV (0..1, top-left origin matching
    // Vulkan/PostProcessRenderer). Returns false behind the camera.
    static bool projectToScreen(const glm::mat4& viewProjection,
                                const glm::vec3& world, glm::vec2& outUv,
                                float* outDepth = nullptr);

    // Projects a sphere source to screen UV, normalised screen-space radius
    // (fraction of screen height) and clip-space depth.
    static bool projectSphereSource(const glm::mat4& viewProjection,
                                    const glm::vec3& center, float radius,
                                    glm::vec2& outUv, float& outScreenRadius,
                                    float& outDepth);

    // Optical ghost k of count along the source -> image-centre axis, mirrored
    // through the centre by the same factor used in PostProcessRenderer.
    static glm::vec2 lensFlareGhostPosition(const glm::vec2& sourceUv,
                                            int index, int count);

    // Source-mask threshold energy used by the lens-flare shader.
    static float lensFlareEnergy(float sourceMask, float threshold);

    // Vertical image fraction covered by a sphere of radius R at distance d
    // with vertical FOV (degrees).
    static float sphereImageHeightFraction(float radius, float distance,
                                           float fovDegrees);
};
