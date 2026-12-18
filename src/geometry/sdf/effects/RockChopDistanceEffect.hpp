#pragma once
#include "src/geometry/sdf/effects/SignedDistanceEffect.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>

// Turns any base SDF (the test catalogue uses a cube) into a rock:
//
//   * a deterministic set of half-space cuts chops the base into facets;
//     the cut directions and depths are seeded from the rock's world position,
//     so two rocks stamped at different positions never share a silhouette;
//   * a polynomial smooth max rounds every cut edge instead of leaving the
//     razor intersection of a plain max();
//   * a low-amplitude four-octave Perlin displacement roughens the remaining
//     surface (also seeded per rock).
//
// The returned field is divided by its conservative Lipschitz bound, exactly
// like the other effects, so the octree classification and the raymarcher can
// still treat it as a valid (conservative) signed distance field. The zero set
// is unchanged by that normalization.
class RockChopDistanceEffect : public SignedDistanceEffect {
public:
    float noiseAmplitude;
    float noiseFrequency;

    // cutCount is clamped to kMaxCuts; cutInsetFraction is the fraction of the
    // base bounding radius the planes are pushed into the rock (0 = a tangent
    // graze, 0.5 = a deep cut); smoothRadius is the world-space smax rounding.
    RockChopDistanceEffect(SignedDistanceFunction &function_,
                           float noiseAmplitude_, float noiseFrequency_,
                           float smoothRadius, int cutCount,
                           float cutInsetFraction,
                           const Transformation &model, float bias);
    float distance(const glm::vec3 &p) const override;

private:
    struct CutPlane {
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        float offset = 0.0f; // plane at center + normal * offset
    };
    static constexpr int kMaxCuts = 24;

    std::array<CutPlane, kMaxCuts> cuts_{};
    int cutCount_ = 0;
    float smoothRadius_ = 0.0f;
    float noiseGradBound_ = 0.0f;
    glm::vec3 noiseOffset_{0.0f};

    // Polynomial smooth maximum (smax): max(a, b) with the seam rounded over a
    // band of width k. Both inputs are conservative distance fields, so the
    // result is a conservative distance field with the same zero set as a hard
    // intersection (up to the rounding material added near the seam).
    static float smoothMax(float a, float b, float k);

    // Position-seeded 32-bit hash. Floats are hashed by bit pattern so the
    // result is deterministic across runs and platforms for the same rock.
    static uint32_t hashPosition(const glm::vec3 &position, float scale,
                                 uint32_t salt);
};
