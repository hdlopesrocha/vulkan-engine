#pragma once

#include <glm/glm.hpp>

#include "HeightFunction.hpp"
#include "../sdf/core/SignedDistanceFunction.hpp"

// Open World procedural terrain as a signed distance field, implementing
// Inigo Quilez's "fBM SDF" construction (iquilezles.org/articles/fbmsdf):
//
//   - sdBase(p) is an infinite lattice of spheres with random radii on the
//     corners of each unit grid cell (the eight nearest corners are enough
//     because radii stay <= half a cell).
//   - Each octave clips its sphere-grid field against the inflated host field
//     (smooth max) and unions it with the host (smooth min), then rotates and
//     doubles the lattice frequency for the next octave while halving the
//     amplitude. That keeps the result a well-behaved SDF instead of adding
//     an arbitrary height signal to a distance.
//   - The host is a plane at `offset`; the field is infinite downward like a
//     heightfield SDF, so finite scenes clip it with a box/sphere through
//     IntersectedDistanceFunction.
//
// The noise parameters mirror MainSceneLoader's HeightMap noise
// (GradientPerlinSurface(height, 1 / (256 * tileSize), -64) with
// tileSize = 16, 16 octaves and weight decay 0.5): amplitude 2048, frequency
// 1/4096, offset -64, 16 octaves, gain 0.5. The default parameter values are
// exposed as kMainHeightMap* constants below.
class OpenWorldSurface : public HeightFunction, public SignedDistanceFunction {
public:
    // MainSceneLoader's HeightMap noise constants
    // (MainSceneLoader.hpp: GradientPerlinSurface(height, 1/(256*tileSize), -64),
    // tileSize = 16, GradientPerlinSurface's 16 octaves and weight *= 0.5).
    static constexpr int kMainHeightMapTileSize = 16;
    static constexpr float kMainHeightMapAmplitude = 2048.0f;
    static constexpr float kMainHeightMapFrequency =
        1.0f / (256.0f * static_cast<float>(kMainHeightMapTileSize));
    static constexpr float kMainHeightMapOffset = -64.0f;
    static constexpr int kMainHeightMapOctaves = 16;
    static constexpr float kMainHeightMapWeightDecay = 0.5f;

    struct Parameters {
        // MainScene HeightMap noise parameters. `amplitude` is the world-space
        // maximum radius of the base sphere-grid (the terrain relief scale);
        // `frequency` is the lattice base frequency; `offset` places the host
        // plane (the sea/lowland base height); `octaves` and `gain` are the
        // octave count and per-octave amplitude/weight decay. Defaults match
        // MainSceneLoader's GradientPerlinSurface arguments exactly.
        float amplitude = kMainHeightMapAmplitude;
        float frequency = kMainHeightMapFrequency;
        float offset = kMainHeightMapOffset;
        int octaves = kMainHeightMapOctaves;
        float gain = kMainHeightMapWeightDecay;

        // IQ's fBM SDF layer controls, both proportional to the current
        // octave scale s: clip the noise sphere field against the host
        // inflated by `inflation * s`, then smooth-union the result with the
        // host using smoothness `smoothness * s` (article defaults 0.1/0.3).
        float inflation = 0.1f;
        float smoothness = 0.3f;
    };

    OpenWorldSurface();
    explicit OpenWorldSurface(const Parameters& parameters);

    // SignedDistanceFunction over the full 3D fBM field. Negative inside the
    // terrain (below the surface), positive above it. Infinite horizontally
    // and downward, like a terrain heightfield; clip it to a finite domain.
    float distance(const glm::vec3 &p) const override;
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;

    // Compatibility height-field query: traces the column from above with the
    // SDF and returns the top surface height at (x, z). The primary OpenWorld
    // path uses distance() directly, so this is only for height-map callers.
    float getHeightAt(float x, float z) const override;

    const Parameters& parameters() const { return params_; }

private:
    Parameters params_;
    float cellSize_ = 4096.0f;
    float radiusScale_ = 0.5f;
    float gain_ = 0.5f;
    float smoothness_ = 0.3f;
    float inflation_ = 0.1f;
    int octaves_ = 16;
};
