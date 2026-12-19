#include "src/world/terrain/FibonacciTerrainCurve.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

glm::vec2 FibonacciTerrainCurve::positionAt(float t) const {
    const float omega =
        2.0f * std::numbers::pi_v<float> * curvatureFrequency;
    const float lateral =
        curvature * (std::sin(omega * t + phase) - std::sin(phase));
    return origin + direction * (length * t) + normal * lateral;
}

glm::vec2 FibonacciTerrainCurve::tangentAt(float t) const {
    const float omega =
        2.0f * std::numbers::pi_v<float> * curvatureFrequency;
    const float lateralSlope =
        curvature * omega * std::cos(omega * t + phase);
    glm::vec2 tangent = direction * length + normal * lateralSlope;
    const float len = glm::length(tangent);
    if (len > 1.0e-6f) return tangent / len;
    const float dirLen = glm::length(direction);
    return dirLen > 1.0e-6f ? direction / dirLen : glm::vec2(1.0f, 0.0f);
}

float FibonacciTerrainCurve::distanceTo(float x, float z, float* outT) const {
    const glm::vec2 p(x, z);
    float bestT = 0.5f;
    float bestSq = std::numeric_limits<float>::infinity();

    if (points.size() >= 2) {
        const int segmentCount = static_cast<int>(points.size()) - 1;
        for (int i = 0; i < segmentCount; ++i) {
            const glm::vec2 a = points[static_cast<std::size_t>(i)];
            const glm::vec2 b = points[static_cast<std::size_t>(i) + 1];
            const glm::vec2 ab = b - a;
            const float lenSq = glm::dot(ab, ab);
            float local = 0.0f;
            if (lenSq > 1.0e-12f) {
                local = std::clamp(glm::dot(p - a, ab) / lenSq, 0.0f, 1.0f);
            }
            const glm::vec2 q = a + ab * local;
            const glm::vec2 d = p - q;
            const float distSq = glm::dot(d, d);
            if (distSq < bestSq) {
                bestSq = distSq;
                bestT = (static_cast<float>(i) + local) /
                        static_cast<float>(segmentCount);
            }
        }
    } else {
        const glm::vec2 d = p - origin;
        bestSq = glm::dot(d, d);
        bestT = 0.0f;
    }

    // Local Newton refinement on the analytic centerline. Start from the
    // closest polyline parameter and stop within the [0,1] domain; only accept
    // an improvement over the segment approximation.
    float t = std::clamp(bestT, 0.0f, 1.0f);
    const float omega =
        2.0f * std::numbers::pi_v<float> * curvatureFrequency;
    for (int iteration = 0; iteration < 4; ++iteration) {
        const float angle = omega * t + phase;
        const glm::vec2 c = origin + direction * (length * t) +
            normal * (curvature * (std::sin(angle) - std::sin(phase)));
        const glm::vec2 c1 = direction * length +
            normal * (curvature * omega * std::cos(angle));
        const glm::vec2 c2 =
            normal * (-curvature * omega * omega * std::sin(angle));
        const glm::vec2 delta = c - p;
        const float denom =
            glm::dot(c1, c1) + glm::dot(delta, c2);
        if (!(std::abs(denom) > 1.0e-6f)) break;
        const float step = glm::dot(delta, c1) / denom;
        const float next = std::clamp(t - step, 0.0f, 1.0f);
        if (!std::isfinite(next) || std::abs(next - t) < 1.0e-6f) {
            t = next;
            break;
        }
        t = next;
    }
    const glm::vec2 refinedC = positionAt(t);
    const glm::vec2 refinedDelta = refinedC - p;
    const float refinedSq = glm::dot(refinedDelta, refinedDelta);
    if (std::isfinite(refinedSq) && refinedSq < bestSq) {
        bestSq = refinedSq;
        bestT = t;
    }
    if (outT) *outT = bestT;
    return std::sqrt(std::max(bestSq, 0.0f));
}
