#include "src/geometry/mapping/SurfaceMappingGeodesic.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/mapping/SurfaceMappingSdf.hpp"

namespace {
constexpr int kMaxSteps = 64;
constexpr float kEps1 = 1.0e-3f;
constexpr float kMinGradient = 1.0e-6f;

glm::vec3 normalizeOr(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    if (!std::isfinite(len) || len < 1.0e-9f) return fallback;
    return v / len;
}
}  // namespace

glm::mat3 SurfaceMappingGeodesic::minimalRotation(const glm::vec3& n1,
                                                  const glm::vec3& n2) {
    const glm::vec3 a = normalizeOr(n1, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 b = normalizeOr(n2, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 axis = glm::cross(a, b);
    const float c = glm::clamp(glm::dot(a, b), -1.0f, 1.0f);
    if (c < -0.9999f) {
        const glm::vec3 perp = (std::abs(a.x) < 0.9f) ? glm::vec3(1.0f, 0.0f, 0.0f)
                                                      : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 ax = normalizeOr(glm::cross(a, perp), glm::vec3(1.0f, 0.0f, 0.0f));
        // 180-degree rotation about ax: 2 ax ax^T - I
        glm::mat3 R(0.0f);
        for (int col = 0; col < 3; ++col)
            for (int row = 0; row < 3; ++row)
                R[col][row] = 2.0f * ax[col] * ax[row] -
                              (col == row ? 1.0f : 0.0f);
        return R;
    }
    // Rodrigues skew matrix J with J v = axis x v (GLM M[col][row]).
    glm::mat3 J(0.0f);
    J[1][0] = -axis.z; J[2][0] = axis.y;
    J[0][1] = axis.z;  J[2][1] = -axis.x;
    J[0][2] = -axis.y; J[1][2] = axis.x;
    const float inv = 1.0f / (1.0f + c);
    return glm::mat3(1.0f) + J + inv * (J * J);
}

glm::vec3 SurfaceMappingGeodesic::projectOntoTangent(const glm::vec3& v,
                                                     const glm::vec3& n) {
    return v - n * glm::dot(v, n);
}

glm::mat3 SurfaceMappingGeodesic::tangentFrame(const glm::vec3& normal,
                                               glm::vec3& e1,
                                               glm::vec3& e2) {
    const glm::vec3 n = normalizeOr(normal, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 ref = (std::abs(n.y) < 0.9f) ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                 : glm::vec3(1.0f, 0.0f, 0.0f);
    e1 = normalizeOr(projectOntoTangent(ref, n), glm::vec3(1.0f, 0.0f, 0.0f));
    e2 = glm::normalize(glm::cross(n, e1));
    glm::mat3 basis(0.0f);
    basis[0] = e1;
    basis[1] = e2;
    basis[2] = n;
    return basis;
}

bool SurfaceMappingGeodesic::projectOntoSurface(const SurfaceMappingSdf& sdf,
                                                const glm::vec3& start,
                                                glm::vec3& outP,
                                                glm::vec3& outNormal,
                                                int maxIterations,
                                                float tolerance) {
    glm::vec3 p = start;
    const int iters = std::clamp(maxIterations, 1, 32);
    const float tol = std::max(tolerance, 1.0e-5f);
    for (int i = 0; i < iters; ++i) {
        float f = 0.0f;
        glm::vec3 g(0.0f);
        if (!sdf.valueAndGradient(p, f, g)) return false;
        const float g2 = glm::dot(g, g);
        if (!std::isfinite(f) || !std::isfinite(g2) || g2 < kMinGradient * kMinGradient)
            return false;
        if (std::abs(f) <= tol) {
            outNormal = normalizeOr(g, glm::vec3(0.0f));
            if (glm::length(outNormal) < 0.5f) return false;
            outP = p;
            return true;
        }
        glm::vec3 step = g * (f / g2);
        // Guard absurd Newton jumps from discontinuous/CSG-heavy cells.
        const float stepLen = glm::length(step);
        if (!std::isfinite(stepLen)) return false;
        if (stepLen > 64.0f) return false;
        p -= step;
    }
    float f = 0.0f;
    glm::vec3 g(0.0f);
    if (!sdf.valueAndGradient(p, f, g)) return false;
    if (std::abs(f) > tol * 4.0f) return false;
    const float gl = glm::length(g);
    if (gl < kMinGradient) return false;
    outNormal = g / gl;
    outP = p;
    return true;
}

SurfaceMappingGeodesic::Result SurfaceMappingGeodesic::logMap(
    const SurfaceMappingSdf& sdf,
    const glm::vec3& query,
    const glm::vec3& seedPos,
    const glm::vec3& seedNormalIn,
    const glm::vec3& seedE1In,
    float maxWalkDist,
    int integrationSteps,
    bool curvatureAware,
    float sharpFeatureTolerance,
    float minWalkDistance) {
    Result result;
    const int steps = std::clamp(integrationSteps, 1, kMaxSteps);
    const float maxWalk = std::max(maxWalkDist, 1.0e-3f);
    const float minWalk = std::max(minWalkDistance, 1.0e-4f);
    const float sharpTol = std::clamp(sharpFeatureTolerance, 0.01f, 1.0f);
    const glm::vec3 seedNormal = normalizeOr(seedNormalIn, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 seedE1 = normalizeOr(projectOntoTangent(seedE1In, seedNormal),
                                         glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::vec3 seedE2 = glm::normalize(glm::cross(seedNormal, seedE1));

    result.remaining = glm::length(query - seedPos);
    if (!std::isfinite(result.remaining) || result.remaining > maxWalk) return result;

    glm::vec3 cur = query;
    glm::vec3 prev = query;
    float accum = 0.0f;
    float value = 0.0f;
    glm::vec3 grad(0.0f);
    if (!sdf.valueAndGradient(cur, value, grad)) return result;
    float gradLen = glm::length(grad);
    if (!std::isfinite(gradLen) || gradLen < kMinGradient) return result;
    glm::vec3 n = grad / gradLen;
    glm::mat3 transport(1.0f);

    glm::vec3 gradPos = cur;
    glm::vec3 prevGrad = grad;
    glm::vec3 prevGradPos = cur;
    bool haveSecant = false;
    float maxCurvature = 0.0f;
    int executed = 0;

    for (int i = 0; i < steps; ++i) {
        const glm::vec3 dir = seedPos - cur;
        glm::vec3 v = projectOntoTangent(dir, n);
        const float lenV = glm::length(v);
        if (!std::isfinite(lenV) || lenV < kEps1) break;
        v /= lenV;

        float tau = 0.0f;
        float tau2 = 0.0f;
        float alpha = 0.0f;
        float alpha2 = 0.0f;
        if (curvatureAware) {
            float curvature = 0.0f;
            if (haveSecant) {
                const float ds = glm::length(gradPos - prevGradPos);
                if (ds > 1.0e-8f) curvature = glm::dot(grad - prevGrad, v) / ds;
            }
            maxCurvature = std::max(maxCurvature, std::abs(curvature));
            alpha = -curvature / gradLen;
            alpha2 = alpha * alpha;
            const float s = glm::length(dir) / float(steps - i);
            tau = s * std::sqrt(2.0f / (std::sqrt(1.0f + s * s * alpha2) + 1.0f));
            tau2 = tau * tau;
        } else {
            tau = glm::length(dir) / float(steps - i);
        }

        const glm::vec3 stepPos = cur + tau * v + (0.5f * tau2) * alpha * n;
        float fNext = 0.0f;
        glm::vec3 gradNext(0.0f);
        if (!sdf.valueAndGradient(stepPos, fNext, gradNext)) return result;
        const float gradNextLen = glm::length(gradNext);
        if (!std::isfinite(gradNextLen) || gradNextLen < kMinGradient) return result;
        const glm::vec3 nNext = gradNext / gradNextLen;
        const glm::vec3 next = stepPos - gradNext * (fNext / (gradNextLen * gradNextLen));
        if (!std::isfinite(next.x) || !std::isfinite(next.y) || !std::isfinite(next.z))
            return result;
        if (glm::dot(nNext, n) < 1.0f - sharpTol) return result;

        transport = transport * minimalRotation(nNext, n);

        if (curvatureAware) {
            const float tau2a2 = tau2 * alpha2;
            const float speedMid = std::sqrt(1.0f + 0.25f * tau2a2);
            const float speedEnd = std::sqrt(1.0f + tau2a2);
            accum += (tau / 6.0f) * (1.0f + 4.0f * speedMid + speedEnd);
        } else {
            accum += glm::length(next - cur);
        }
        if (accum + glm::length(next - seedPos) > maxWalk) {
            result.remaining = glm::length(next - seedPos);
            return result;
        }

        prev = cur;
        cur = next;
        n = nNext;
        gradLen = gradNextLen;
        prevGrad = grad;
        prevGradPos = gradPos;
        grad = gradNext;
        gradPos = stepPos;
        haveSecant = true;
        executed = i + 1;
    }

    const float finalDist = glm::length(cur - seedPos);
    result.remaining = finalDist;
    if (!std::isfinite(finalDist) || finalDist >= minWalk) return result;
    accum += finalDist;

    const glm::vec3 seedT = projectOntoTangent(prev - seedPos, seedNormal);
    const float seedTLen = glm::length(seedT);
    if (!std::isfinite(seedTLen) || seedTLen < kEps1) {
        // Degenerate arrival at the seed: any tangent direction is acceptable
        // only when the query itself is on the seed; use e1 for stability.
        result.uv = glm::vec2(accum, 0.0f);
    } else {
        const glm::vec3 t = seedT / seedTLen;
        result.uv = accum * glm::vec2(glm::dot(t, seedE1), glm::dot(t, seedE2));
    }
    result.ok = true;
    result.distance = accum;
    result.curvature = maxCurvature;
    result.steps = executed;
    result.transport = transport * minimalRotation(seedNormal, n);
    return result;
}
