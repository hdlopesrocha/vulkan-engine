#include "src/core/animation/AnimationModifier.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

uint32_t splitmix32(uint32_t& state) {
    uint32_t z = (state += 0x9e3779b9u);
    z = (z ^ (z >> 16u)) * 0x85ebca6bu;
    z = (z ^ (z >> 13u)) * 0xc2b2ae35u;
    return z ^ (z >> 16u);
}

float hashUnit(uint32_t x, uint32_t seed) {
    uint32_t state = x ^ (seed * 0x9e3779b9u);
    const uint32_t h = splitmix32(state);
    return static_cast<float>(h >> 8u) * (1.0f / 16777216.0f);
}

float hashSigned(uint32_t x, uint32_t seed) {
    return hashUnit(x, seed) * 2.0f - 1.0f;
}

float fade(float t) {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

// 1D value noise interpolated with a quintic fade; output in [-1, 1].
float smoothValueNoise(float x, uint32_t seed) {
    const float fl = std::floor(x);
    const int64_t i = static_cast<int64_t>(fl);
    const float f = x - fl;
    const float a = hashSigned(static_cast<uint32_t>(i), seed);
    const float b = hashSigned(static_cast<uint32_t>(i + 1), seed);
    return a + (b - a) * fade(f);
}

// 3D gradient noise (quintic fade, trilinear blend), output roughly [-1, 1].
float gradientNoise3D(const glm::vec3& p, uint32_t seed) {
    const glm::vec3 fl(std::floor(p.x), std::floor(p.y), std::floor(p.z));
    const glm::vec3 f = p - fl;
    const glm::vec3 u = f * f * f * (f * (f * 6.0f - 15.0f) + 10.0f);
    const int64_t ix = static_cast<int64_t>(fl.x);
    const int64_t iy = static_cast<int64_t>(fl.y);
    const int64_t iz = static_cast<int64_t>(fl.z);

    auto corner = [&](int64_t dx, int64_t dy, int64_t dz) {
        const uint32_t hx = static_cast<uint32_t>(ix + dx);
        const uint32_t hy = static_cast<uint32_t>(iy + dy);
        const uint32_t hz = static_cast<uint32_t>(iz + dz);
        uint32_t state = hx * 374761393u + hy * 668265263u + hz * 2147483647u + seed * 1274126177u;
        const uint32_t h = splitmix32(state);
        glm::vec3 grad;
        grad.x = hashSigned(h, seed ^ 1u);
        grad.y = hashSigned(h, seed ^ 2u);
        grad.z = hashSigned(h, seed ^ 3u);
        const float len = glm::length(grad);
        if (len > 1e-5f) grad /= len;
        return glm::dot(grad, f - glm::vec3(dx, dy, dz));
    };

    const float n000 = corner(0, 0, 0);
    const float n100 = corner(1, 0, 0);
    const float n010 = corner(0, 1, 0);
    const float n110 = corner(1, 1, 0);
    const float n001 = corner(0, 0, 1);
    const float n101 = corner(1, 0, 1);
    const float n011 = corner(0, 1, 1);
    const float n111 = corner(1, 1, 1);

    const float nx00 = n000 + (n100 - n000) * u.x;
    const float nx10 = n010 + (n110 - n010) * u.x;
    const float nx01 = n001 + (n101 - n001) * u.x;
    const float nx11 = n011 + (n111 - n011) * u.x;
    const float nxy0 = nx00 + (nx10 - nx00) * u.y;
    const float nxy1 = nx01 + (nx11 - nx01) * u.y;
    return (nxy0 + (nxy1 - nxy0) * u.z) * 0.95f;
}

float evaluateModifierComponent(const AnimationModifier& m, int component,
                                double timeSeconds) {
    const double t = timeSeconds;
    const double freq = static_cast<double>(m.frequency);
    const double phase = static_cast<double>(m.phase);
    const double compOffset = static_cast<double>(component) * 0.731;
    switch (m.type) {
        case AnimationModifierType::Sine:
            return static_cast<float>(std::sin(kTwoPi * freq * t + phase));
        case AnimationModifierType::Oscillation:
            return static_cast<float>(std::sin(kTwoPi * freq * t + phase +
                                               component * (kTwoPi / 4.0)));
        case AnimationModifierType::PerlinNoise: {
            const glm::vec3 p(static_cast<float>(t * freq + compOffset * 13.1),
                              static_cast<float>(compOffset * 7.3 + m.seed * 0.01),
                              static_cast<float>(m.seed * 0.37 + component * 3.17));
            return std::clamp(gradientNoise3D(p, m.seed + static_cast<uint32_t>(component) * 17u),
                              -1.0f, 1.0f);
        }
        case AnimationModifierType::Fbm: {
            const int octaves = std::clamp(m.octaves, 1, 8);
            const float lac = std::max(m.lacunarity, 1.0f);
            const float gain = std::clamp(m.gain, 0.0f, 1.0f);
            float sum = 0.0f;
            float weight = 0.0f;
            float f = static_cast<float>(freq);
            float a = 1.0f;
            for (int i = 0; i < octaves; ++i) {
                const glm::vec3 p(static_cast<float>(t) * f + compOffset * 13.1f,
                                  static_cast<float>(m.seed) * 0.13f + i * 11.7f,
                                  component * 5.3f + static_cast<float>(m.seed) * 0.37f);
                sum += gradientNoise3D(p, m.seed + static_cast<uint32_t>(i) * 31u +
                                               static_cast<uint32_t>(component) * 17u) * a;
                weight += a;
                f *= lac;
                a *= gain;
            }
            return std::clamp(sum / std::max(weight, 1e-5f), -1.0f, 1.0f);
        }
        case AnimationModifierType::Circular: {
            if (component == 0 || component == 1) {
                const double angle = kTwoPi * freq * t + phase;
                const double c = std::cos(angle);
                const double s = std::sin(angle);
                const float radius = (component == 0)
                    ? m.amplitude.x
                    : m.amplitude.y;
                if (std::fabs(radius) > 1e-6f) {
                    return static_cast<float>(component == 0 ? c : s);
                }
                return static_cast<float>(component == 0 ? c : s);
            }
            return 0.0f;
        }
        case AnimationModifierType::SpringDamping: {
            const double omega = kTwoPi * freq;
            const double zeta = std::max(static_cast<double>(m.damping), 0.0);
            const double tt = std::max(0.0, t);
            return static_cast<float>(std::exp(-zeta * tt) *
                                      std::cos(omega * tt + phase));
        }
        case AnimationModifierType::SmoothRandom:
            return smoothValueNoise(static_cast<float>(t * freq) +
                                    static_cast<float>(component) * 19.3f + 0.5f,
                                    m.seed + static_cast<uint32_t>(component) * 101u);
        case AnimationModifierType::DeterministicRandom: {
            const double rate = std::max(static_cast<double>(freq), 1e-4);
            const int64_t bucket = static_cast<int64_t>(std::floor(t * rate));
            const uint32_t key = static_cast<uint32_t>(bucket) * 2654435761u +
                                 static_cast<uint32_t>(component) * 2246822519u;
            return hashSigned(key, m.seed);
        }
    }
    return 0.0f;
}

}  // namespace

AnimationValue AnimationModifier::apply(const AnimationValue& base, double timeSeconds) const {
    if (!enabled) return base;
    const int components = base.componentCount();
    AnimationValue result = base;
    const AnimationValueType valueType = base.type;
    const bool quat = (valueType == AnimationValueType::Quat);
    for (int c = 0; c < components; ++c) {
        float delta = evaluateModifierComponent(*this, c, timeSeconds);
        float amp = amplitude[static_cast<glm::length_t>(c < 4 ? c : 0)];
        if (valueType == AnimationValueType::Bool || valueType == AnimationValueType::Int) {
            // Scalar bool/int modifiers use the x amplitude and offset.
            amp = amplitude.x;
        }
        const float baseComp = base.component(c);
        const float off = offset[static_cast<glm::length_t>(c < 4 ? c : 0)];
        float value = baseComp;
        switch (blend) {
            case AnimationModifierBlend::Add:
                value = baseComp + off + amp * delta;
                break;
            case AnimationModifierBlend::Multiply:
                value = baseComp * (1.0f + off + amp * delta);
                break;
            case AnimationModifierBlend::Replace:
                value = off + amp * delta;
                break;
        }
        result.setComponent(c, value);
    }
    if (quat) result = result.normalized();
    return result;
}
