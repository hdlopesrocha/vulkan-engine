#include "src/core/animation/AnimationTrack.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr double kTimeEpsilon = 1e-9;

double easeValue(InterpolationMode mode, double u) {
    switch (mode) {
        case InterpolationMode::Linear:
        case InterpolationMode::Constant:
            return u;
        case InterpolationMode::Smoothstep:
            return u * u * (3.0 - 2.0 * u);
        case InterpolationMode::EaseIn:
            return u * u;
        case InterpolationMode::EaseOut:
            return 1.0 - (1.0 - u) * (1.0 - u);
        case InterpolationMode::EaseInOut:
            return u < 0.5 ? 4.0 * u * u * u
                           : 1.0 - std::pow(-2.0 * u + 2.0, 3.0) / 2.0;
        default:
            return u;
    }
}

float easeFloat(InterpolationMode mode, float u) {
    return static_cast<float>(easeValue(mode, static_cast<double>(u)));
}

float cubicBezier1D(float u, float p0, float c0, float c1, float p1) {
    const float one = 1.0f - u;
    return one * one * one * p0 +
           3.0f * one * one * u * c0 +
           3.0f * one * u * u * c1 +
           u * u * u * p1;
}

float hermite1D(float u, float p0, float p1, float m0, float m1, float dt) {
    const float u2 = u * u;
    const float u3 = u2 * u;
    const float h00 = 2.0f * u3 - 3.0f * u2 + 1.0f;
    const float h10 = u3 - 2.0f * u2 + u;
    const float h01 = -2.0f * u3 + 3.0f * u2;
    const float h11 = u3 - u2;
    return h00 * p0 + h10 * (dt * m0) + h01 * p1 + h11 * (dt * m1);
}

float catmullRom1D(float u, float p0, float p1, float p2, float p3) {
    const float u2 = u * u;
    const float u3 = u2 * u;
    return 0.5f * ((2.0f * p1) +
                   (-p0 + p2) * u +
                   (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * u3);
}

float tangentComponent(const AnimationKeyframe& key, bool out, int c) {
    const AnimationValue& tangent = out ? key.outTangent : key.inTangent;
    if (c < tangent.componentCount()) return tangent.component(c);
    return c < 4 ? tangent.v[c] : 0.0f;
}

float autoSlope(const std::vector<AnimationKeyframe>& keys, int index, int component) {
    const int n = static_cast<int>(keys.size());
    if (n <= 1) return 0.0f;
    const int i = std::clamp(index, 0, n - 1);
    const float v = keys[i].value.component(component);
    if (i == 0) {
        const double dt = keys[1].timeSeconds - keys[0].timeSeconds;
        if (dt <= kTimeEpsilon) return 0.0f;
        return (keys[1].value.component(component) - v) / static_cast<float>(dt);
    }
    if (i == n - 1) {
        const double dt = keys[n - 1].timeSeconds - keys[n - 2].timeSeconds;
        if (dt <= kTimeEpsilon) return 0.0f;
        return (v - keys[n - 2].value.component(component)) / static_cast<float>(dt);
    }
    const double dt = keys[i + 1].timeSeconds - keys[i - 1].timeSeconds;
    if (dt <= kTimeEpsilon) return 0.0f;
    return (keys[i + 1].value.component(component) -
            keys[i - 1].value.component(component)) / static_cast<float>(dt);
}

AnimationValue evaluateSegment(const std::vector<AnimationKeyframe>& keys,
                               int leftIndex, double timeSeconds,
                               InterpolationMode defaultInterpolation) {
    const AnimationKeyframe& left = keys[leftIndex];
    const AnimationKeyframe& right = keys[leftIndex + 1];
    const double span = right.timeSeconds - left.timeSeconds;
    InterpolationMode mode = left.interpolation;
    if (mode == InterpolationMode::Inherit) mode = defaultInterpolation;
    const int components = left.value.componentCount();
    AnimationValue result = left.value;

    if (span <= kTimeEpsilon) {
        result = right.value;
        return result;
    }
    const double ud = std::clamp((timeSeconds - left.timeSeconds) / span, 0.0, 1.0);
    if (mode == InterpolationMode::Constant) {
        return left.value;
    }

    const bool quat = (left.value.type == AnimationValueType::Quat);
    if (quat && (mode == InterpolationMode::Linear ||
                 mode == InterpolationMode::Smoothstep ||
                 mode == InterpolationMode::EaseIn ||
                 mode == InterpolationMode::EaseOut ||
                 mode == InterpolationMode::EaseInOut)) {
        const double t = easeValue(mode, ud);
        const glm::quat a = left.value.quat();
        const glm::quat b = right.value.quat();
        glm::quat q = glm::slerp(a, b, static_cast<float>(t));
        if (glm::dot(a, b) < 0.0f) {
            // slerp uses the shortest path in GLM; normalizing keeps it safe.
        }
        return AnimationValue::fromQuat(q);
    }

    const float u = static_cast<float>(ud);
    if (mode == InterpolationMode::CubicBezier) {
        const float ux = static_cast<float>(ud);
        // Control x positions use the normalized handle x; control values use
        // the handle y as a fraction of the segment value difference.
        const float cx0 = left.bezierOut.x;
        const float cx1 = 1.0f - right.bezierIn.x;
        // Solve for the Bezier parameter matching normalized time ux.
        float s = ux;
        for (int iter = 0; iter < 8; ++iter) {
            const float one = 1.0f - s;
            const float x = 3.0f * one * one * s * cx0 +
                            3.0f * one * s * s * cx1 + s * s * s;
            const float dx = 3.0f * one * one * cx0 +
                             6.0f * one * s * (cx1 - cx0) +
                             3.0f * s * s * (1.0f - cx1);
            if (std::fabs(dx) < 1e-5f) break;
            const float next = s - (x - ux) / dx;
            if (std::fabs(next - s) < 1e-6f) { s = std::clamp(next, 0.0f, 1.0f); break; }
            s = std::clamp(next, 0.0f, 1.0f);
        }
        for (int c = 0; c < components; ++c) {
            const float p0 = left.value.component(c);
            const float p1 = right.value.component(c);
            const float diff = p1 - p0;
            const float c0 = p0 + left.bezierOut.y * diff;
            const float c1 = p1 - right.bezierIn.y * diff;
            result.setComponent(c, cubicBezier1D(s, p0, c0, c1, p1));
        }
    } else if (mode == InterpolationMode::Hermite) {
        const float dt = static_cast<float>(span);
        for (int c = 0; c < components; ++c) {
            const float p0 = left.value.component(c);
            const float p1 = right.value.component(c);
            const float m0 = left.useCustomTangents
                ? tangentComponent(left, true, c)
                : autoSlope(keys, leftIndex, c);
            const float m1 = right.useCustomTangents
                ? tangentComponent(right, false, c)
                : autoSlope(keys, leftIndex + 1, c);
            result.setComponent(c, hermite1D(u, p0, p1, m0, m1, dt));
        }
    } else if (mode == InterpolationMode::CatmullRom) {
        const int n = static_cast<int>(keys.size());
        const int i0 = std::max(0, leftIndex - 1);
        const int i1 = leftIndex;
        const int i2 = std::min(n - 1, leftIndex + 1);
        const int i3 = std::min(n - 1, leftIndex + 2);
        for (int c = 0; c < components; ++c) {
            const float p0 = keys[i0].value.component(c);
            const float p1 = keys[i1].value.component(c);
            const float p2 = keys[i2].value.component(c);
            const float p3 = keys[i3].value.component(c);
            result.setComponent(c, catmullRom1D(u, p0, p1, p2, p3));
        }
    } else {
        const float t = easeFloat(mode, u);
        for (int c = 0; c < components; ++c) {
            const float a = left.value.component(c);
            const float b = right.value.component(c);
            result.setComponent(c, a + (b - a) * t);
        }
    }
    if (quat) result = result.normalized();
    return result;
}

}  // namespace

void AnimationTrack::sortKeyframes() {
    std::stable_sort(keyframes.begin(), keyframes.end(),
                     [](const AnimationKeyframe& a, const AnimationKeyframe& b) {
                         return a.timeSeconds < b.timeSeconds;
                     });
}

int AnimationTrack::addKeyframe(double timeSeconds, const AnimationValue& value,
                                InterpolationMode interpolation, bool replaceEqual) {
    timeSeconds = std::max(0.0, timeSeconds);
    if (replaceEqual) {
        for (size_t i = 0; i < keyframes.size(); ++i) {
            if (std::fabs(keyframes[i].timeSeconds - timeSeconds) <= 1e-7) {
                keyframes[i].value = value;
                keyframes[i].interpolation = interpolation;
                sortKeyframes();
                for (size_t j = 0; j < keyframes.size(); ++j) {
                    if (std::fabs(keyframes[j].timeSeconds - timeSeconds) <= 1e-7)
                        return static_cast<int>(j);
                }
            }
        }
    }
    AnimationKeyframe key;
    key.timeSeconds = timeSeconds;
    key.value = value;
    key.interpolation = interpolation;
    key.id = static_cast<int>(keyframes.size());
    keyframes.push_back(key);
    sortKeyframes();
    int index = 0;
    for (size_t i = 0; i < keyframes.size(); ++i) {
        if (keyframes[i].id == key.id) { index = static_cast<int>(i); break; }
    }
    return index;
}

void AnimationTrack::removeKeyframe(int index) {
    if (index < 0 || index >= static_cast<int>(keyframes.size())) return;
    keyframes.erase(keyframes.begin() + index);
}

void AnimationTrack::moveKeyframe(int index, double newTimeSeconds) {
    if (index < 0 || index >= static_cast<int>(keyframes.size())) return;
    keyframes[index].timeSeconds = std::max(0.0, newTimeSeconds);
    sortKeyframes();
}

void AnimationTrack::setInterpolation(int index, InterpolationMode mode) {
    if (index < 0 || index >= static_cast<int>(keyframes.size())) return;
    keyframes[index].interpolation = mode;
}

bool AnimationTrack::evaluateBase(double timeSeconds, AnimationValue& out) const {
    if (keyframes.empty()) return false;
    if (keyframes.size() == 1) {
        out = keyframes.front().value;
        return true;
    }
    if (timeSeconds <= keyframes.front().timeSeconds) {
        out = keyframes.front().value;
        return true;
    }
    if (timeSeconds >= keyframes.back().timeSeconds) {
        out = keyframes.back().value;
        return true;
    }
    // Find the last key with time <= timeSeconds.
    int leftIndex = 0;
    for (size_t i = 1; i < keyframes.size(); ++i) {
        if (keyframes[i].timeSeconds <= timeSeconds + kTimeEpsilon) {
            leftIndex = static_cast<int>(i);
        } else {
            break;
        }
    }
    if (leftIndex >= static_cast<int>(keyframes.size()) - 1) {
        out = keyframes.back().value;
        return true;
    }
    out = evaluateSegment(keyframes, leftIndex, timeSeconds, defaultInterpolation);
    return true;
}

bool AnimationTrack::evaluate(double timeSeconds, AnimationValue& out) const {
    if (!enabled) return false;
    AnimationValue base;
    if (!evaluateBase(timeSeconds, base)) return false;
    for (const AnimationModifier& modifier : modifiers) {
        base = modifier.apply(base, timeSeconds);
    }
    out = base;
    return true;
}
