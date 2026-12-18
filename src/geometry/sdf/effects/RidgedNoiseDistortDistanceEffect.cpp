#include "src/geometry/sdf/effects/RidgedNoiseDistortDistanceEffect.hpp"
#include <algorithm>
#include <cmath>
#include <stb/stb_perlin.h>

namespace {
// Six octaves at lacunarity 2 / gain 0.5. The normalized ridge field has a
// conservative analytic gradient bound of 18.3 per unit frequency:
// six octave terms of 2 * |grad perlin| (<= 3) / normalization 1.96875.
// The distort signal is remapped to [-1, 1], which doubles that bound.
constexpr int kRidgedOctaves = 6;
constexpr float kRidgedLacunarity = 2.0f;
constexpr float kRidgedGain = 0.5f;
constexpr float kRidgedGradientBound = 36.6f;
} // namespace

RidgedNoiseDistortDistanceEffect::RidgedNoiseDistortDistanceEffect(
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

float RidgedNoiseDistortDistanceEffect::ridgedFractal(
    const glm::vec3 &p, float frequency, int octaves, float lacunarity,
    float gain, const glm::vec3 &seedOffset) {
    float total = 0.0f;
    float norm = 0.0f;
    float freq = frequency;
    float amp = 1.0f;

    for (int i = 0; i < octaves; ++i) {
        const float n = stb_perlin_noise3(
            p.x * freq + seedOffset.x,
            p.y * freq + seedOffset.y,
            p.z * freq + seedOffset.z,
            0, 0, 0);
        // |n| folds the signed Perlin field into a crease at n = 0; squaring
        // sharpens the crest and deepens the valleys.
        float ridge = 1.0f - std::fabs(n);
        ridge *= ridge;
        total += amp * ridge;
        norm += amp;
        freq *= lacunarity;
        amp *= gain;
    }

    return norm > 1.0e-6f ? total / norm : 0.0f;
}

glm::vec3 RidgedNoiseDistortDistanceEffect::distortRidgedFractal(
    const glm::vec3 &p, float frequency, int octaves, float lacunarity,
    float gain) {
    // Per-axis lattice offsets decorrelate the three ridge fields.
    const glm::vec3 offsets[3] = {
        glm::vec3(0.0f),
        glm::vec3(100.0f),
        glm::vec3(200.0f)};

    glm::vec3 total(0.0f);
    for (int axis = 0; axis < 3; ++axis) {
        const float ridge = ridgedFractal(p, frequency, octaves, lacunarity,
                                          gain, offsets[axis]);
        total[axis] = 2.0f * ridge - 1.0f;
    }
    return total;
}

float RidgedNoiseDistortDistanceEffect::distance(const glm::vec3 &p) const {
    const glm::vec3 localP = p - m_model.translate;
    glm::vec3 noise = distortRidgedFractal(
        localP + offset, frequency, kRidgedOctaves, kRidgedLacunarity,
        kRidgedGain);
    noise.x = Math::brightnessAndContrast(noise.x, brightness, contrast);
    noise.y = Math::brightnessAndContrast(noise.y, brightness, contrast);
    noise.z = Math::brightnessAndContrast(noise.z, brightness, contrast);

    const glm::vec3 newLocalPos = localP + amplitude * noise;
    const float d = function.distance(newLocalPos + m_model.translate);

    // The warped query space is not an isometry. Scale the field by the
    // conservative Jacobian bound so sphere tracing and the octree half-
    // diagonal test never overstep.
    const float maxJacobian =
        kRidgedGradientBound * std::abs(amplitude) * std::abs(frequency) *
        std::max(1.0f, std::abs(contrast));
    return d / (1.0f + maxJacobian);
}
