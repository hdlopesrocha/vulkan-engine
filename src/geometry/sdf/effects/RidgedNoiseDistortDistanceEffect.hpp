#pragma once
#include "src/geometry/sdf/effects/SignedDistanceEffect.hpp"
#include <glm/glm.hpp>
#include "src/core/math/Math.hpp"

// Ridged-noise domain warp. Each axis samples a normalized six-octave ridged
// field: 1 - |Perlin| squared per octave, so the zero crossings become sharp
// crests instead of the smooth undulation of PerlinDistortDistanceEffect.
// The [-1,1] displacement is applied as a query-space offset before the base
// field is evaluated, exactly like PerlinDistortDistanceEffect.
class RidgedNoiseDistortDistanceEffect : public SignedDistanceEffect {
    public:
    float amplitude;
    float frequency;
    glm::vec3 offset;
    float brightness;
    float contrast;
    RidgedNoiseDistortDistanceEffect(SignedDistanceFunction &function_, float amplitude_, float frequency_, glm::vec3 offset_, float brightness_, float contrast_, const Transformation &model, float bias);
    float distance(const glm::vec3 &p) const override;

    private:
    // Normalized ridged multifractal in [0, 1]. seedOffset decorrelates the
    // three per-axis fields in noise space (after the frequency scale).
    static float ridgedFractal(const glm::vec3 &p, float frequency,
                               int octaves, float lacunarity, float gain,
                               const glm::vec3 &seedOffset);
    // Per-axis decorrelated ridged displacement in [-1, 1].
    static glm::vec3 distortRidgedFractal(const glm::vec3 &p, float frequency,
                                          int octaves, float lacunarity,
                                          float gain);
};
