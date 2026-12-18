#include "src/geometry/sdf/effects/RockChopDistanceEffect.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

#include <stb/stb_perlin.h>

RockChopDistanceEffect::RockChopDistanceEffect(
    SignedDistanceFunction &function_,
    float noiseAmplitude_,
    float noiseFrequency_,
    float smoothRadius,
    int cutCount,
    float cutInsetFraction,
    const Transformation &model,
    float bias)
    : SignedDistanceEffect(function_, model,
                           bias + std::abs(noiseAmplitude_) * 1.97f),
      noiseAmplitude(noiseAmplitude_),
      noiseFrequency(noiseFrequency_) {
    const BoundingSphere baseSphere = function_.getBoundingSphere();
    const float baseRadius = std::max(baseSphere.radius, 1.0e-3f);
    const glm::vec3 center = function_.getCenter();

    // Every rock gets its own cuts and noise offset from its world position
    // (and size), so the catalogue grid produces distinct silhouettes.
    const uint32_t seed = hashPosition(model.translate, baseRadius, 0x9E3779B9u);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    std::uniform_real_distribution<float> big(-256.0f, 256.0f);
    noiseOffset_ = glm::vec3(big(rng), big(rng), big(rng));

    smoothRadius_ = std::max(smoothRadius, 0.0f);
    cutCount_ = std::clamp(cutCount, 0, kMaxCuts);
    const float inset =
        std::clamp(cutInsetFraction, 0.0f, 0.45f) * baseRadius;

    const float minStep = std::max(baseRadius * 1.0e-3f, 1.0e-4f);
    for (int i = 0; i < cutCount_; ++i) {
        // Uniform direction on the unit sphere.
        const float z = 2.0f * unit(rng) - 1.0f;
        const float phi = 6.28318530718f * unit(rng);
        const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
        const glm::vec3 normal(r * std::cos(phi), r * std::sin(phi), z);

        // Find the base surface along the cut normal by marching from the
        // center. The base can be any SDF; the bounding radius only caps the
        // search. Placing the plane a fraction of the radius *inside* the
        // found surface guarantees a real cut instead of a tangent graze.
        float t = 0.0f;
        bool hit = false;
        for (int step = 0; step < 64; ++step) {
            const float d = function_.distance(center + normal * t);
            if (std::abs(d) <= minStep) {
                hit = true;
                break;
            }
            t += std::max(std::abs(d), minStep);
            if (t > baseRadius * 2.0f) break;
        }
        if (!hit) t = baseRadius; // degenerate base: cut at the bounding radius
        cuts_[i] = {normal, std::max(t - inset, 0.0f)};
    }

    // Conservative four-octave (gain 0.5, lacunarity 2) fBm gradient bound.
    noiseGradBound_ =
        std::abs(noiseAmplitude) * std::max(noiseFrequency, 0.0f) * 8.0f;
}

float RockChopDistanceEffect::smoothMax(float a, float b, float k) {
    if (!(k > 1.0e-6f)) return std::max(a, b);
    const float h = std::max(k - std::abs(a - b), 0.0f) / k;
    return std::max(a, b) + h * h * k * 0.25f;
}

uint32_t RockChopDistanceEffect::hashPosition(const glm::vec3 &position,
                                              float scale, uint32_t salt) {
    uint32_t h = 2166136261u ^ salt;
    auto mixFloat = [&h](float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        h ^= bits;
        h *= 16777619u;
    };
    mixFloat(position.x);
    mixFloat(position.y);
    mixFloat(position.z);
    mixFloat(scale);
    // Avalanche so nearby grid positions do not share cut patterns.
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    h *= 0x846ca68bu;
    h ^= h >> 16u;
    return h;
}

float RockChopDistanceEffect::distance(const glm::vec3 &p) const {
    float d = function.distance(p);

    // Chop: intersect with every kept half-space, smoothing each seam so the
    // facets meet in rounded edges instead of sharp creases.
    const glm::vec3 local = p - function.getCenter();
    for (int i = 0; i < cutCount_; ++i) {
        const float plane =
            glm::dot(cuts_[i].normal, local) - cuts_[i].offset;
        d = smoothMax(d, plane, smoothRadius_);
    }

    // Weathered surface: four-octave Perlin displacement, seeded per rock.
    if (noiseAmplitude != 0.0f && noiseFrequency > 0.0f) {
        const glm::vec3 q = local + noiseOffset_;
        float sum = 0.0f;
        float amplitude = 1.0f;
        float frequency = noiseFrequency;
        float amplitudeSum = 0.0f;
        for (int octave = 0; octave < 4; ++octave) {
            sum += amplitude * stb_perlin_noise3(
                       q.x * frequency, q.y * frequency, q.z * frequency,
                       0, 0, 0);
            amplitudeSum += amplitude;
            amplitude *= 0.5f;
            frequency *= 2.0f;
        }
        d += noiseAmplitude * (sum / std::max(amplitudeSum, 1.0e-6f));
    }

    // Keep the field conservative for the octree and the raymarcher.
    return d / (1.0f + noiseGradBound_);
}
