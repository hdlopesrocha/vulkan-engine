#pragma once

#include <glm/glm.hpp>

class SurfaceMappingSdf;

// CPU implementation of the Implicit UVs logarithmic-map walk, minimal-rotation
// parallel transport and Newton surface projection. The GPU shader mirror in
// shaders/includes/SurfaceMapping.glsl uses the same step equations; CPU is used
// for automatic seed placement, inter-seed distance/transport precomputation
// and frame/offset alignment.
class SurfaceMappingGeodesic {
public:
    struct Result {
        bool ok = false;
        glm::vec2 uv{0.0f};
        float distance = 0.0f;
        float remaining = 0.0f;
        float curvature = 0.0f;
        int steps = 0;
        glm::mat3 transport{1.0f};
    };

    // Minimal rotation taking n1 onto n2 (Implicit UVs eq. 31), with the
    // antipodal 180-degree fallback.
    static glm::mat3 minimalRotation(const glm::vec3& n1, const glm::vec3& n2);
    static glm::vec3 projectOntoTangent(const glm::vec3& v, const glm::vec3& n);
    static glm::mat3 tangentFrame(const glm::vec3& normal, glm::vec3& e1,
                                  glm::vec3& e2);

    // Newton projection onto the zero level set:
    //   p <- p - f(p) grad(f) / |grad(f)|^2.
    // Iterates are bounded; small/degenerate gradients and non-finite samples
    // fail instead of producing NaNs.
    static bool projectOntoSurface(const SurfaceMappingSdf& sdf,
                                   const glm::vec3& start,
                                   glm::vec3& outP, glm::vec3& outNormal,
                                   int maxIterations = 8,
                                   float tolerance = 1.0e-3f);

    // Geodesic walk from `query` toward the seed at `seedPos` (Algorithm 1).
    // Returns the local log-map coordinates in the seed frame (e1, cross(n,e1)),
    // accumulated geodesic distance, parallel transport seed->query and the
    // bounded step count.
    static Result logMap(const SurfaceMappingSdf& sdf,
                         const glm::vec3& query,
                         const glm::vec3& seedPos,
                         const glm::vec3& seedNormal,
                         const glm::vec3& seedE1,
                         float maxWalkDist,
                         int integrationSteps,
                         bool curvatureAware,
                         float sharpFeatureTolerance = 0.35f,
                         float minWalkDistance = 0.05f);
};
