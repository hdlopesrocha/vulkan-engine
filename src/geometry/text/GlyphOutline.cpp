#include "src/geometry/text/GlyphOutline.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace text {
namespace {

float segmentDistance(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b) {
    const glm::vec2 ab = b - a;
    const float denom = glm::dot(ab, ab);
    const float t = (denom > 1.0e-12f)
        ? glm::clamp(glm::dot(p - a, ab) / denom, 0.0f, 1.0f)
        : 0.0f;
    return glm::length(p - (a + ab * t));
}

float boxDistance(const glm::vec2& p, const glm::vec2& mn, const glm::vec2& mx) {
    const glm::vec2 q = glm::max(glm::max(mn - p, p - mx), glm::vec2(0.0f));
    return glm::length(q);
}

glm::vec2 secondDerivative(const GlyphCurve& c, float t) {
    switch (c.type) {
        case GlyphCurveType::Line:
            return glm::vec2(0.0f);
        case GlyphCurveType::Quadratic:
            return 2.0f * (c.p2 - 2.0f * c.p1 + c.p0);
        case GlyphCurveType::Cubic: {
            const glm::vec2 a = c.p2 - 2.0f * c.p1 + c.p0;
            const glm::vec2 b = c.p3 - 2.0f * c.p2 + c.p1;
            return 6.0f * ((1.0f - t) * a + t * b);
        }
    }
    return glm::vec2(0.0f);
}

float refineClosest(const glm::vec2& p, const GlyphCurve& c, float t) {
    t = glm::clamp(t, 0.0f, 1.0f);
    for (int i = 0; i < 10; ++i) {
        const glm::vec2 d = c.pointAt(t) - p;
        const glm::vec2 dv = c.derivativeAt(t);
        const float f = glm::dot(d, dv);
        const float fp = glm::dot(dv, dv) + glm::dot(d, secondDerivative(c, t));
        if (std::abs(fp) < 1.0e-12f) break;
        const float next = glm::clamp(t - f / fp, 0.0f, 1.0f);
        if (std::abs(next - t) < 1.0e-7f) {
            t = next;
            break;
        }
        t = next;
    }
    return glm::length(c.pointAt(t) - p);
}

float curveDistance(const glm::vec2& p, const GlyphCurve& c, float best) {
    if (c.type == GlyphCurveType::Line) {
        return std::min(best, segmentDistance(p, c.p0, c.p1));
    }
    glm::vec2 mn = glm::min(glm::min(c.p0, c.p1), glm::min(c.p2, c.p3));
    glm::vec2 mx = glm::max(glm::max(c.p0, c.p1), glm::max(c.p2, c.p3));
    if (boxDistance(p, mn, mx) >= best) return best;

    // Coarse scan identifies the basin(s); Newton then converges to the true
    // closest point. Two minima can exist on a looping cubic, so the best
    // sample and its neighbours are each refined.
    constexpr int kSamples = 16;
    float sampleDist[kSamples + 1];
    float localBest = std::numeric_limits<float>::max();
    int localIndex = 0;
    for (int i = 0; i <= kSamples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSamples);
        sampleDist[i] = glm::length(c.pointAt(t) - p);
        if (sampleDist[i] < localBest) {
            localBest = sampleDist[i];
            localIndex = i;
        }
    }
    float result = std::min(best, localBest);
    for (int offset = -1; offset <= 1; ++offset) {
        const int i = std::clamp(localIndex + offset, 0, kSamples);
        const float t = static_cast<float>(i) / static_cast<float>(kSamples);
        result = std::min(result, refineClosest(p, c, t));
    }
    // Endpoints are exact roots of the closest-point equation; include them.
    result = std::min(result, glm::length(c.p0 - p));
    result = std::min(result, glm::length(c.endPoint() - p));
    return result;
}

void includePoint(glm::vec2& mn, glm::vec2& mx, const glm::vec2& p) {
    mn = glm::min(mn, p);
    mx = glm::max(mx, p);
}

// Exact extrema of one curve per axis (endpoints + roots of B'(t)), so the
// glyph bounds are not inflated by control points that lie outside the curve.
void includeCurveBounds(glm::vec2& mn, glm::vec2& mx, const GlyphCurve& c) {
    includePoint(mn, mx, c.p0);
    includePoint(mn, mx, c.endPoint());
    if (c.type == GlyphCurveType::Line) return;
    for (int axis = 0; axis < 2; ++axis) {
        if (c.type == GlyphCurveType::Quadratic) {
            const float denom = c.p2[axis] - 2.0f * c.p1[axis] + c.p0[axis];
            if (std::abs(denom) > 1.0e-12f) {
                const float t = (c.p0[axis] - c.p1[axis]) / denom;
                if (t > 0.0f && t < 1.0f) includePoint(mn, mx, c.pointAt(t));
            }
        } else {
            const float a = c.p3[axis] - 3.0f * c.p2[axis] + 3.0f * c.p1[axis] - c.p0[axis];
            const float b = 2.0f * (c.p2[axis] - 2.0f * c.p1[axis] + c.p0[axis]);
            const float d = c.p1[axis] - c.p0[axis];
            float roots[2] = {-1.0f, -1.0f};
            int rootCount = 0;
            if (std::abs(a) < 1.0e-12f) {
                if (std::abs(b) > 1.0e-12f) roots[rootCount++] = -d / b;
            } else {
                const float disc = b * b - 4.0f * a * d;
                if (disc >= 0.0f) {
                    const float s = std::sqrt(disc);
                    roots[rootCount++] = (-b + s) / (2.0f * a);
                    roots[rootCount++] = (-b - s) / (2.0f * a);
                }
            }
            for (int i = 0; i < rootCount; ++i) {
                if (roots[i] > 0.0f && roots[i] < 1.0f)
                    includePoint(mn, mx, c.pointAt(roots[i]));
            }
        }
    }
}

void flattenCurve(const GlyphCurve& c, std::vector<glm::vec2>& out, int depth) {
    if (c.type == GlyphCurveType::Line) {
        out.push_back(c.p1);
        return;
    }
    const glm::vec2 end = c.endPoint();
    const glm::vec2 chord = end - c.p0;
    const float chordLen = glm::length(chord);
    float flatness = 0.0f;
    if (c.type == GlyphCurveType::Quadratic) {
        flatness = (chordLen > 1.0e-8f)
            ? std::abs(glm::dot(c.p1 - c.p0, glm::vec2(-chord.y, chord.x)) / chordLen)
            : glm::length(c.p1 - c.p0);
    } else {
        const glm::vec2 n = (chordLen > 1.0e-8f)
            ? glm::vec2(-chord.y, chord.x) / chordLen
            : glm::vec2(0.0f);
        flatness = std::max(std::abs(glm::dot(c.p1 - c.p0, n)),
                            std::abs(glm::dot(c.p2 - c.p0, n)));
    }
    if (depth >= 9 || flatness < 2.0e-4f) {
        out.push_back(end);
        return;
    }
    // de Casteljau split at t = 0.5.
    if (c.type == GlyphCurveType::Quadratic) {
        const glm::vec2 a = (c.p0 + c.p1) * 0.5f;
        const glm::vec2 b = (c.p1 + c.p2) * 0.5f;
        const glm::vec2 m = (a + b) * 0.5f;
        GlyphCurve left; left.type = GlyphCurveType::Quadratic; left.p0 = c.p0; left.p1 = a; left.p2 = m;
        GlyphCurve right; right.type = GlyphCurveType::Quadratic; right.p0 = m; right.p1 = b; right.p2 = c.p2;
        flattenCurve(left, out, depth + 1);
        flattenCurve(right, out, depth + 1);
    } else {
        const glm::vec2 a = (c.p0 + c.p1) * 0.5f;
        const glm::vec2 b = (c.p1 + c.p2) * 0.5f;
        const glm::vec2 d = (c.p2 + c.p3) * 0.5f;
        const glm::vec2 e = (a + b) * 0.5f;
        const glm::vec2 f = (b + d) * 0.5f;
        const glm::vec2 m = (e + f) * 0.5f;
        GlyphCurve left; left.type = GlyphCurveType::Cubic;
        left.p0 = c.p0; left.p1 = a; left.p2 = e; left.p3 = m;
        GlyphCurve right; right.type = GlyphCurveType::Cubic;
        right.p0 = m; right.p1 = f; right.p2 = d; right.p3 = c.p3;
        flattenCurve(left, out, depth + 1);
        flattenCurve(right, out, depth + 1);
    }
}

} // namespace

void GlyphOutline::updateBounds() {
    if (contours.empty()) {
        min = glm::vec2(0.0f);
        max = glm::vec2(0.0f);
        m_windingContours.clear();
        m_windingDirty = true;
        return;
    }
    glm::vec2 mn(std::numeric_limits<float>::max());
    glm::vec2 mx(-std::numeric_limits<float>::max());
    for (const GlyphContour& contour : contours) {
        for (const GlyphCurve& c : contour.curves) {
            if (!c.isFinite()) continue;
            includeCurveBounds(mn, mx, c);
        }
    }
    if (mn.x > mx.x) {
        min = glm::vec2(0.0f);
        max = glm::vec2(0.0f);
    } else {
        min = mn;
        max = mx;
    }
    m_windingDirty = true;
}

void GlyphOutline::finalize() {
    updateBounds();
    ensureWinding();
}

void GlyphOutline::ensureWinding() const {
    if (!m_windingDirty) return;
    m_windingContours.clear();
    m_windingContours.reserve(contours.size());
    for (const GlyphContour& contour : contours) {
        if (contour.curves.size() < 2) continue;
        std::vector<glm::vec2> poly;
        poly.reserve(contour.curves.size() * 4);
        poly.push_back(contour.curves.front().p0);
        for (const GlyphCurve& c : contour.curves) {
            flattenCurve(c, poly, 0);
        }
        if (contour.closed && poly.size() >= 3) {
            if (glm::distance(poly.front(), poly.back()) > 1.0e-6f) {
                poly.push_back(poly.front());
            }
            m_windingContours.push_back(std::move(poly));
        }
    }
    m_windingDirty = false;
}

int GlyphOutline::windingNumber(const glm::vec2& p) const {
    ensureWinding();
    int winding = 0;
    for (const std::vector<glm::vec2>& poly : m_windingContours) {
        const size_t n = poly.size();
        if (n < 3) continue;
        for (size_t i = 0; i < n; ++i) {
            const glm::vec2& a = poly[i];
            const glm::vec2& b = poly[(i + 1) % n];
            const float isLeft = (b.x - a.x) * (p.y - a.y) - (p.x - a.x) * (b.y - a.y);
            if (a.y <= p.y) {
                if (b.y > p.y && isLeft > 0.0f) ++winding;
            } else if (b.y <= p.y && isLeft < 0.0f) {
                --winding;
            }
        }
    }
    return winding;
}

float GlyphOutline::distance(const glm::vec2& p) const {
    if (contours.empty()) return std::numeric_limits<float>::max() * 0.5f;
    float best = std::numeric_limits<float>::max();
    for (const GlyphContour& contour : contours) {
        for (const GlyphCurve& c : contour.curves) {
            if (!c.isFinite()) continue;
            best = curveDistance(p, c, best);
        }
    }
    if (best == std::numeric_limits<float>::max()) return best;
    return (windingNumber(p) != 0) ? -best : best;
}

} // namespace text
