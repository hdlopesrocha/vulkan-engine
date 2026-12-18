#include "src/geometry/sdf/effects/RidgedNoiseCarveDistanceEffect.hpp"
#include <algorithm>
#include <cmath>
#include <stb/stb_perlin.h>

namespace {
// Keep this in sync with RidgedNoiseDistortDistanceEffect.cpp and
// shaders/includes/sdf/effects/RidgedNoiseCommon.glsl.
constexpr int kRidgedOctaves = 6;
constexpr float kRidgedLacunarity = 2.0f;
constexpr float kRidgedGain = 0.5f;
constexpr float kRidgedGradientBound = 18.3f;
} // namespace

RidgedNoiseCarveDistanceEffect::RidgedNoiseCarveDistanceEffect(
    SignedDistanceFunction &function_,
    float amplitude_,
    float frequency_,
    glm::vec3 offset_,
    float brightness_,
    float contrast_,
    const Transformation &model,
    float bias)
    : SignedDistanceEffect(
          function_, model,
          bias + std::abs(amplitude_) *
                     std::max(1.0f, std::abs(contrast_))),
      amplitude(amplitude_),
      frequency(frequency_),
      offset(offset_),
      brightness(brightness_),
      contrast(contrast_) {
}

float RidgedNoiseCarveDistanceEffect::ridgedFractal(
    const glm::vec3 &p, float frequency, int octaves, float lacunarity,
    float gain) {
    float total = 0.0f;
    float norm = 0.0f;
    float freq = frequency;
    float amp = 1.0f;

    for (int i = 0; i < octaves; ++i) {
        const float n = stb_perlin_noise3(
            p.x * freq, p.y * freq, p.z * freq, 0, 0, 0);
        float ridge = 1.0f - std::fabs(n);
        ridge *= ridge;
        total += amp * ridge;
        norm += amp;
        freq *= lacunarity;
        amp *= gain;
    }

    return norm > 1.0e-6f ? total / norm : 0.0f;
}

float RidgedNoiseCarveDistanceEffect::ridgedCarveFractal(
    const glm::vec3 &p, float threshold, float frequency, int octaves,
    float lacunarity, float gain) {
    const float noiseValue = ridgedFractal(p, frequency, octaves, lacunarity,
                                           gain);
    return noiseValue > threshold ? noiseValue - threshold : 0.0f;
}

float RidgedNoiseCarveDistanceEffect::distance(const glm::vec3 &p) const {
    const glm::vec3 localP = p - m_model.translate;
    const float d = function.distance(p);
    float noise = ridgedCarveFractal(localP + offset, threshold, frequency,
                                     kRidgedOctaves, kRidgedLacunarity,
                                     kRidgedGain);
    noise = Math::brightnessAndContrast(noise, brightness, contrast);

    const float carved = d + noise * amplitude;
    const float maxGrad =
        kRidgedGradientBound * std::abs(amplitude) * std::abs(frequency) *
        std::max(1.0f, std::abs(contrast));
    return carved / (1.0f + maxGrad);
}
