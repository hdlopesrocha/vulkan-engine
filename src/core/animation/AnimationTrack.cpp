#include "src/core/animation/AnimationTrack.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/core/animation/AnimationJson.hpp"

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
    if (keyframes.empty()) valueType = value.type;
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

void AnimationTrack::inferValueType() {
    if (!keyframes.empty()) valueType = keyframes.front().value.type;
}

bool AnimationTrack::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (propertyId.empty()) return fail("track propertyId is empty");
    for (size_t i = 0; i < keyframes.size(); ++i) {
        const AnimationKeyframe& key = keyframes[i];
        if (!std::isfinite(key.timeSeconds) || key.timeSeconds < 0.0)
            return fail("track keyframe time must be finite and non-negative");
        if (i > 0 && key.timeSeconds + kTimeEpsilon < keyframes[i - 1].timeSeconds)
            return fail("track keyframes are not time sorted");
    }
    for (const AnimationTrackConstraint& c : constraints) {
        if (c.type.empty()) return fail("track constraint type is empty");
        if (!c.parameters.isObject()) return fail("track constraint parameters must be an object");
    }
    return true;
}

namespace {

AnimationValue extrapolateLinear(const std::vector<AnimationKeyframe>& keys,
                                 double timeSeconds, bool before) {
    AnimationValue result = before ? keys.front().value : keys.back().value;
    if (result.type == AnimationValueType::Bool ||
        result.type == AnimationValueType::Int ||
        result.type == AnimationValueType::Quat)
        return result;
    const AnimationKeyframe& a = before ? keys[0] : keys[keys.size() - 2];
    const AnimationKeyframe& b = before ? keys[1] : keys[keys.size() - 1];
    const InterpolationMode mode = a.interpolation == InterpolationMode::Inherit
        ? InterpolationMode::Linear : a.interpolation;
    if (mode == InterpolationMode::Constant) return result;
    const double span = b.timeSeconds - a.timeSeconds;
    if (span <= kTimeEpsilon) return result;
    const double dt = before ? (timeSeconds - a.timeSeconds) : (timeSeconds - b.timeSeconds);
    const int n = result.componentCount();
    for (int i = 0; i < n; ++i) {
        const double slope = (static_cast<double>(b.value.component(i)) -
                              static_cast<double>(a.value.component(i))) / span;
        result.setComponent(i, static_cast<float>(static_cast<double>(result.component(i)) + slope * dt));
    }
    return result;
}

bool readConstraintValue(const geojson::Value& obj, const char* key, int component,
                         float& out) {
    const geojson::Value* v = animationJsonMember(obj, key);
    if (!v) return false;
    if (animationJsonIsFiniteNumber(*v)) {
        out = static_cast<float>(v->number);
        return true;
    }
    if (v->isArray() && !v->array.empty()) {
        const size_t index = std::min(static_cast<size_t>(component), v->array.size() - 1);
        if (animationJsonIsFiniteNumber(v->array[index])) {
            out = static_cast<float>(v->array[index].number);
            return true;
        }
    }
    return false;
}

void applyConstraint(const AnimationTrackConstraint& constraint, AnimationValue& value) {
    if (!constraint.enabled) return;
    std::string type = constraint.type;
    for (char& ch : type) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const int n = value.componentCount();
    if (type == "clamp" || type == "min_max" || type == "minmax" ||
        type == "limit" || type == "range") {
        for (int i = 0; i < n; ++i) {
            float lo = 0.0f, hi = 0.0f;
            const bool hasLo = readConstraintValue(constraint.parameters, "min", i, lo);
            const bool hasHi = readConstraintValue(constraint.parameters, "max", i, hi);
            float c = value.component(i);
            if (hasLo && c < lo) c = lo;
            if (hasHi && c > hi) c = hi;
            value.setComponent(i, c);
        }
        return;
    }
    if (type == "wrap") {
        for (int i = 0; i < n; ++i) {
            float lo = 0.0f, period = 0.0f;
            const bool hasLo = readConstraintValue(constraint.parameters, "min", i, lo);
            const bool hasPeriod = readConstraintValue(constraint.parameters, "period", i, period);
            if (!hasPeriod) readConstraintValue(constraint.parameters, "range", i, period);
            if (!hasPeriod || period <= 0.0f) continue;
            float c = value.component(i) - (hasLo ? lo : 0.0f);
            c = std::fmod(c, period);
            if (c < 0.0f) c += period;
            value.setComponent(i, c + (hasLo ? lo : 0.0f));
        }
        return;
    }
    if (type == "quantize" || type == "step" || type == "snap") {
        for (int i = 0; i < n; ++i) {
            float step = 0.0f;
            if (!readConstraintValue(constraint.parameters, "step", i, step) || step <= 0.0f)
                continue;
            value.setComponent(i, std::round(value.component(i) / step) * step);
        }
        return;
    }
    if (type == "normalize" && value.type == AnimationValueType::Quat) {
        value = value.normalized();
    }
}

AnimationValue applyConstraints(const std::vector<AnimationTrackConstraint>& constraints,
                                AnimationValue value) {
    for (const AnimationTrackConstraint& constraint : constraints)
        applyConstraint(constraint, value);
    return value;
}

} // namespace

bool AnimationTrack::evaluateBase(double timeSeconds, AnimationValue& out) const {
    if (keyframes.empty()) return false;
    if (keyframes.size() == 1) {
        out = keyframes.front().value;
        return true;
    }
    const double first = keyframes.front().timeSeconds;
    const double last = keyframes.back().timeSeconds;
    const double span = last - first;
    double localTime = timeSeconds;
    if (span > kTimeEpsilon) {
        if (extrapolation == AnimationExtrapolationMode::Loop) {
            double wrapped = std::fmod(timeSeconds - first, span);
            if (wrapped < 0.0) wrapped += span;
            localTime = first + wrapped;
        } else if (extrapolation == AnimationExtrapolationMode::PingPong) {
            const double period = 2.0 * span;
            double p = std::fmod(timeSeconds - first, period);
            if (p < 0.0) p += period;
            const double folded = p <= span ? p : period - p;
            localTime = first + folded;
        }
    }
    if (localTime < first) {
        if (extrapolation == AnimationExtrapolationMode::Linear) {
            out = extrapolateLinear(keyframes, localTime, true);
            return true;
        }
        out = keyframes.front().value;
        return true;
    }
    if (localTime > last) {
        if (extrapolation == AnimationExtrapolationMode::Linear) {
            out = extrapolateLinear(keyframes, localTime, false);
            return true;
        }
        out = keyframes.back().value;
        return true;
    }
    timeSeconds = localTime;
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
    out = applyConstraints(constraints, base);
    return true;
}
