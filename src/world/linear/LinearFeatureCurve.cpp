#include "src/world/linear/LinearFeatureCurve.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

float safeLength(const glm::vec2& v) {
    return std::sqrt(v.x * v.x + v.y * v.y);
}

glm::vec2 safeNormalize(const glm::vec2& v, const glm::vec2& fallback) {
    const float len = safeLength(v);
    if (len > 1.0e-7f && std::isfinite(len)) return v / len;
    const float fb = safeLength(fallback);
    if (fb > 1.0e-7f && std::isfinite(fb)) return fallback / fb;
    return glm::vec2(1.0f, 0.0f);
}

glm::vec3 safeNormalize3(const glm::vec3& v, const glm::vec3& fallback) {
    const float len2 = glm::dot(v, v);
    if (len2 > 1.0e-12f && std::isfinite(len2)) return v / std::sqrt(len2);
    return fallback;
}

float clampFiniteWidth(float width, float fallback) {
    if (!std::isfinite(width) || !(width > 0.0f)) return fallback;
    return std::clamp(width, 0.25f, 128.0f);
}

glm::vec2 limitTangent(const glm::vec2& tangent, float maxLength) {
    const float len = safeLength(tangent);
    if (!(len > 1.0e-7f) || !std::isfinite(len)) return glm::vec2(0.0f);
    return len > maxLength ? tangent * (maxLength / len) : tangent;
}

} // namespace

LinearFeatureCurve::LinearFeatureCurve(
    std::vector<LinearFeatureControlPoint> controlPoints,
    float defaultWidth, int subdivisionsPerSegment)
    : defaultWidth_(clampFiniteWidth(defaultWidth, 6.0f)),
      subdivisions_(std::clamp(subdivisionsPerSegment, 4, 64)) {
    // Clean consecutive duplicates while preserving order.
    controlPoints_.reserve(controlPoints.size());
    for (LinearFeatureControlPoint point : controlPoints) {
        if (!std::isfinite(point.position.x) ||
            !std::isfinite(point.position.z)) {
            continue;
        }
        if (!controlPoints_.empty()) {
            const glm::vec2 a(controlPoints_.back().position.x,
                              controlPoints_.back().position.z);
            const glm::vec2 b(point.position.x, point.position.z);
            if (safeLength(b - a) < 0.05f) continue;
        }
        point.width = clampFiniteWidth(point.width, 0.0f);
        if (!std::isfinite(point.up.x) || !std::isfinite(point.up.y) ||
            !std::isfinite(point.up.z) ||
            glm::dot(point.up, point.up) < 1.0e-8f) {
            point.up = glm::vec3(0.0f, 1.0f, 0.0f);
        } else {
            point.up = glm::normalize(point.up);
        }
        controlPoints_.push_back(point);
    }
    build();
}

void LinearFeatureCurve::build() {
    positions_.clear();
    widths_.clear();
    tangents_.clear();
    support_.clear();
    supportPositions_.clear();
    supportDistances_.clear();
    supportWidths_.clear();
    supportUps_.clear();
    controlDistances_.clear();
    length_ = 0.0f;
    valid_ = false;
    const std::size_t n = controlPoints_.size();
    if (n < 2) {
        if (n == 1) controlDistances_.push_back(0.0f);
        return;
    }

    positions_.resize(n);
    widths_.resize(n);
    tangents_.assign(n, glm::vec2(0.0f));
    for (std::size_t i = 0; i < n; ++i) {
        positions_[i] = glm::vec2(controlPoints_[i].position.x,
                                  controlPoints_[i].position.z);
        widths_[i] = clampFiniteWidth(controlPoints_[i].width, defaultWidth_);
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (i == 0) {
            tangents_[i] = positions_[1] - positions_[0];
        } else if (i + 1 == n) {
            tangents_[i] = positions_[n - 1] - positions_[n - 2];
        } else {
            const glm::vec2 d0 = positions_[i] - positions_[i - 1];
            const glm::vec2 d1 = positions_[i + 1] - positions_[i];
            glm::vec2 tangent = 0.5f * (d0 + d1);
            const float minLen =
                std::min(safeLength(d0), safeLength(d1));
            if (minLen > 1.0e-5f)
                tangent = limitTangent(tangent, 1.5f * minLen);
            tangents_[i] = tangent;
        }
    }

    const std::size_t segmentCount = n - 1;
    support_.reserve(segmentCount * static_cast<std::size_t>(subdivisions_) +
                     1);
    controlDistances_.assign(n, 0.0f);
    float distance = 0.0f;
    for (std::size_t seg = 0; seg < segmentCount; ++seg) {
        if (seg > 0) controlDistances_[seg] = distance;
        for (int j = 0; j <= subdivisions_; ++j) {
            if (seg > 0 && j == 0) continue;
            const float u = static_cast<float>(j) /
                            static_cast<float>(subdivisions_);
            SupportPoint support;
            support.position = hermitePosition(static_cast<int>(seg), u);
            support.width = interpolatedWidth(static_cast<int>(seg), u);
            support.up = interpolatedUp(static_cast<int>(seg), u);
            support.segment = static_cast<int>(seg);
            support.u = u;
            if (!support_.empty()) {
                const float step =
                    safeLength(support.position - support_.back().position);
                if (std::isfinite(step)) distance += step;
            }
            support.distance = distance;
            support_.push_back(support);
        }
    }
    controlDistances_[n - 1] = distance;
    length_ = distance;
    valid_ = length_ > 1.0e-4f;
    if (!valid_) {
        if (n == 1) controlDistances_[0] = 0.0f;
        return;
    }
    supportPositions_.reserve(support_.size());
    supportDistances_.reserve(support_.size());
    supportWidths_.reserve(support_.size());
    supportUps_.reserve(support_.size());
    for (const SupportPoint& support : support_) {
        supportPositions_.push_back(support.position);
        supportDistances_.push_back(support.distance);
        supportWidths_.push_back(support.width);
        supportUps_.push_back(support.up);
    }
}

glm::vec2 LinearFeatureCurve::hermitePosition(int segment, float u) const {
    const std::size_t n = positions_.size();
    const int i1 = std::clamp(segment, 0, static_cast<int>(n) - 2);
    const int i2 = i1 + 1;
    const float u2 = u * u;
    const float u3 = u2 * u;
    const float h00 = 2.0f * u3 - 3.0f * u2 + 1.0f;
    const float h10 = u3 - 2.0f * u2 + u;
    const float h01 = -2.0f * u3 + 3.0f * u2;
    const float h11 = u3 - u2;
    return h00 * positions_[static_cast<std::size_t>(i1)] +
           h10 * tangents_[static_cast<std::size_t>(i1)] +
           h01 * positions_[static_cast<std::size_t>(i2)] +
           h11 * tangents_[static_cast<std::size_t>(i2)];
}

glm::vec2 LinearFeatureCurve::hermiteDerivative(int segment, float u) const {
    const std::size_t n = positions_.size();
    const int i1 = std::clamp(segment, 0, static_cast<int>(n) - 2);
    const int i2 = i1 + 1;
    const float u2 = u * u;
    const float d0 = 6.0f * u2 - 6.0f * u;
    const float d1 = 3.0f * u2 - 4.0f * u + 1.0f;
    const float d2 = -6.0f * u2 + 6.0f * u;
    const float d3 = 3.0f * u2 - 2.0f * u;
    // A zero derivative is a degenerate tangency; fall back to the chord.
    const glm::vec2 derivative =
        d0 * positions_[static_cast<std::size_t>(i1)] +
        d1 * tangents_[static_cast<std::size_t>(i1)] +
        d2 * positions_[static_cast<std::size_t>(i2)] +
        d3 * tangents_[static_cast<std::size_t>(i2)];
    if (safeLength(derivative) > 1.0e-6f) return derivative;
    return segmentChord(segment);
}

float LinearFeatureCurve::interpolatedWidth(int segment, float u) const {
    const int i1 = std::clamp(segment, 0,
                              static_cast<int>(widths_.size()) - 2);
    const int i2 = i1 + 1;
    return glm::mix(widths_[static_cast<std::size_t>(i1)],
                    widths_[static_cast<std::size_t>(i2)],
                    std::clamp(u, 0.0f, 1.0f));
}

glm::vec3 LinearFeatureCurve::interpolatedUp(int segment, float u) const {
    const int i1 = std::clamp(segment, 0,
                              static_cast<int>(controlPoints_.size()) - 2);
    const int i2 = i1 + 1;
    glm::vec3 up = glm::mix(controlPoints_[static_cast<std::size_t>(i1)].up,
                            controlPoints_[static_cast<std::size_t>(i2)].up,
                            std::clamp(u, 0.0f, 1.0f));
    return safeNormalize3(up, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::vec2 LinearFeatureCurve::segmentChord(int segment) const {
    const int i1 = std::clamp(segment, 0,
                              static_cast<int>(positions_.size()) - 2);
    return positions_[static_cast<std::size_t>(i1 + 1)] -
           positions_[static_cast<std::size_t>(i1)];
}

bool LinearFeatureCurve::sampleAtDistance(float distance,
                                         LinearFeatureFrame& out) const {
    out = LinearFeatureFrame{};
    if (!valid_ || support_.size() < 2 || !std::isfinite(distance))
        return false;
    const float clamped = std::clamp(distance, 0.0f, length_);
    auto it = std::upper_bound(
        supportDistances_.begin(), supportDistances_.end(), clamped);
    std::size_t upper = static_cast<std::size_t>(
        std::distance(supportDistances_.begin(), it));
    if (upper == 0) upper = 1;
    if (upper >= support_.size()) upper = support_.size() - 1;
    const std::size_t lower = upper - 1;
    const SupportPoint& a = support_[lower];
    const SupportPoint& b = support_[upper];
    const float span = b.distance - a.distance;
    const float frac =
        span > 1.0e-8f ? (clamped - a.distance) / span : 0.0f;
    // Support samples skip the duplicated segment start, so a span crossing a
    // control point has a.segment != b.segment: its lower point is the shared
    // corner at segment start (u = 0) of the upper segment.
    const int segment = a.segment == b.segment ? a.segment : b.segment;
    const float uBegin = a.segment == b.segment ? a.u : 0.0f;
    const float uEnd = b.u;
    const float u = glm::mix(uBegin, uEnd, std::clamp(frac, 0.0f, 1.0f));
    out.position = hermitePosition(segment, u);
    const glm::vec2 tangent = safeNormalize(
        hermiteDerivative(segment, u),
        safeNormalize(segmentChord(segment), glm::vec2(1.0f, 0.0f)));
    out.tangent = tangent;
    out.lateral = glm::vec2(-tangent.y, tangent.x);
    out.up = safeNormalize3(glm::mix(a.up, b.up, std::clamp(frac, 0.0f, 1.0f)),
                            glm::vec3(0.0f, 1.0f, 0.0f));
    out.width = interpolatedWidth(segment, u);
    out.distance = clamped;
    out.normalized = length_ > 1.0e-8f ? clamped / length_ : 0.0f;
    out.valid = std::isfinite(out.position.x) &&
                std::isfinite(out.position.y) &&
                std::isfinite(out.width);
    return out.valid;
}

bool LinearFeatureCurve::sampleNormalized(float t,
                                         LinearFeatureFrame& out) const {
    if (!std::isfinite(t)) {
        out = LinearFeatureFrame{};
        return false;
    }
    return sampleAtDistance(std::clamp(t, 0.0f, 1.0f) * length_, out);
}

bool LinearFeatureCurve::closestPoint(const glm::vec2& point,
                                     float& outDistance,
                                     float& outLateral,
                                     float& outCenterDistance,
                                     LinearFeatureFrame* outFrame) const {
    outDistance = std::numeric_limits<float>::max();
    outLateral = 0.0f;
    outCenterDistance = 0.0f;
    if (!valid_ || support_.size() < 2 || !std::isfinite(point.x) ||
        !std::isfinite(point.y)) {
        return false;
    }
    float bestDistSq = std::numeric_limits<float>::max();
    float bestS = 0.0f;
    glm::vec2 bestPoint = support_.front().position;
    for (std::size_t i = 0; i + 1 < support_.size(); ++i) {
        const glm::vec2 a = support_[i].position;
        const glm::vec2 b = support_[i + 1].position;
        const glm::vec2 ab = b - a;
        const float lenSq = glm::dot(ab, ab);
        float local = 0.0f;
        if (lenSq > 1.0e-12f) {
            local = std::clamp(glm::dot(point - a, ab) / lenSq, 0.0f, 1.0f);
        }
        const glm::vec2 q = a + ab * local;
        const glm::vec2 delta = point - q;
        const float distSq = glm::dot(delta, delta);
        if (distSq < bestDistSq) {
            bestDistSq = distSq;
            bestS = glm::mix(support_[i].distance,
                             support_[i + 1].distance, local);
            bestPoint = q;
        }
    }
    LinearFeatureFrame frame;
    if (!sampleAtDistance(bestS, frame)) return false;
    outCenterDistance = bestS;
    const glm::vec2 delta = point - frame.position;
    outLateral = glm::dot(delta, frame.lateral);
    outDistance = safeLength(delta);
    if (outFrame) *outFrame = frame;
    return true;
}

float LinearFeatureCurve::curvatureAtDistance(float distance) const {
    if (!valid_ || !std::isfinite(distance)) return 0.0f;
    const float ds = std::clamp(1.5f, 0.25f, std::max(length_ * 0.25f, 0.25f));
    const float s0 = std::max(0.0f, distance - ds);
    const float s1 = std::min(length_, distance + ds);
    if (!(s1 - s0 > 1.0e-5f)) return 0.0f;
    LinearFeatureFrame a, b;
    if (!sampleAtDistance(s0, a) || !sampleAtDistance(s1, b)) return 0.0f;
    const float cross = a.tangent.x * b.tangent.y -
                        a.tangent.y * b.tangent.x;
    const float dot = glm::clamp(glm::dot(a.tangent, b.tangent), -1.0f, 1.0f);
    const float angle = std::atan2(cross, dot);
    const float k = angle / (s1 - s0);
    return std::isfinite(k) ? std::clamp(k, -0.5f, 0.5f) : 0.0f;
}
