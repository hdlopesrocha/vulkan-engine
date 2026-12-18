#pragma once
#include "src/geometry/sdf/effects/SignedDistanceEffect.hpp"
#include <glm/glm.hpp>
#include "src/core/math/Math.hpp"

// Ridged-noise carve. Sums the normalized six-octave ridged field
// (1 - |Perlin| squared per octave) and only contributes above a threshold,
// so the added distance follows the sharp ridge crests instead of filling the
// whole surface with symmetric bumps.
class RidgedNoiseCarveDistanceEffect : public SignedDistanceEffect {
    public:
    float amplitude;
    float frequency;
    // Threshold is not a constructor argument (matching PerlinCarve); it
    // defaults to the catalogue/brush value and can be overridden through the
    // member (the brush path keeps its UI value in sync).
    float threshold = 0.1f;
    glm::vec3 offset;
    float brightness;
    float contrast;
    RidgedNoiseCarveDistanceEffect(SignedDistanceFunction &function_, float amplitude_, float frequency_, glm::vec3 offset_, float brightness_, float contrast_, const Transformation &model, float bias);
    float distance(const glm::vec3 &p) const override;

    private:
    // Normalized ridged multifractal in [0, 1].
    static float ridgedFractal(const glm::vec3 &p, float frequency,
                               int octaves, float lacunarity, float gain);
    // Positive-only thresholded carve field.
    static float ridgedCarveFractal(const glm::vec3 &p, float threshold,
                                    float frequency, int octaves,
                                    float lacunarity, float gain);
};
