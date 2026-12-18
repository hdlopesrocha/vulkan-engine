#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Open World procedural terrain as a signed distance field, implementing
// Inigo Quilez's "fBM SDF" construction (iquilezles.org/articles/fbmsdf):
//
//   - sdBase(p) is an infinite lattice of random-radius corner primitives (the
//     eight nearest cell corners are enough because radii stay <= half a
//     cell). `Parameters::baseShape` selects how the land solid is built:
//       Sphere:         the original IQ random-sphere lattice field, which can
//                       contain detached overhangs/flyovers above the main
//                       land volume.
//       CappedCylinder: a watertight heightfield whose top surface is sampled
//                       from the topmost crossing of the sphere-lattice fBm
//                       field on a baked column grid and interpolated between
//                       samples. Every vertical column is solid below that
//                       surface toward world -Y (bounded by the map box in
//                       the scene), so detached overhangs/flyovers and enclosed
//                       air pockets are filled without leaving holes.
//     Add new shapes by extending BaseShape and the field construction in
//     OpenWorldSurface.cpp.
//   - Each octave clips its base-grid field against the inflated host field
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
class OpenWorldSurface : public HeightFunction,
                         public SignedDistanceFunction {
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

    // Land-shape construction. New shapes are added here and in the field
    // distance switch in OpenWorldSurface.cpp.
    enum class BaseShape {
        Sphere,         // original IQ random-sphere fBm field (can have flyovers)
        CappedCylinder, // same map top surface, vertical capped columns to -Y
    };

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
        // octave scale s: clip the noise field against the host inflated by
        // `inflation * s`, then smooth-union the result with the host using
        // smoothness `smoothness * s` (article defaults 0.1/0.3).
        float inflation = 0.1f;
        float smoothness = 0.3f;

        // Land-shape mode. CappedCylinder is the Open World default: it samples
        // the fBm map top surface onto a column grid and extrudes every column
        // down toward -Y (bounded by the map box), so detached overhangs/
        // flyovers and air pockets are gone. Select Sphere for the original
        // article field with overhangs, or add another BaseShape for more
        // shapes.
        BaseShape baseShape = BaseShape::CappedCylinder;

        // ── Biome-gated open-field flattening (CappedCylinder top surface) ──
        // When enabled, the biome mask below selects open-field regions; land
        // above `waterLevel` in those regions is flattened to the target level
        // (waterLevel + flattenTargetOffset), while mountain-biome regions keep
        // their relief and may rise directly beside water. Ocean columns below
        // waterLevel are left untouched so the shoreline remains natural.
        bool flattenOpenFields = false;
        float waterLevel = 0.0f;
        // Small positive lift avoids coincident terrain/water zero surfaces;
        // set to 0 for an exact water-plane target.
        float flattenTargetOffset = 0.25f;
        float flattenBiomeScale = 1.0f / 1400.0f;
        float flattenBiomeThreshold = 0.52f;
        float flattenBiomeBlend = 0.12f;
        float flattenBiomeSeed = 19.0f;
        // Vertical softness for the final blend at the target level.
        float flattenEdgeSoftness = 12.0f;

        // ── Ridged erosion-like mountains (CappedCylinder top surface) ─────
        // Optional ridged multifractal applied mainly in the mountain biome
        // (1 - open-field mask): domain-warped (1 - |perlin|)^2 octaves plus
        // thresholded high-frequency gullies that mimic hydraulic drainage
        // carving without running a real erosion simulation.
        bool ridgedMountains = false;
        float ridgeAmplitude = 520.0f;
        float ridgeFrequency = 1.0f / 900.0f;
        int ridgeOctaves = 5;
        float ridgeLacunarity = 2.03f;
        float ridgePersistence = 0.52f;
        float ridgeWarpAmplitude = 0.38f;
        float ridgeWarpFrequency = 1.0f / 2300.0f;
        float ridgeCarveThreshold = 0.22f;
        float ridgeErosionStrength = 0.72f;
        float ridgeBiomeThreshold = 0.52f;
        float ridgeBiomeBlend = 0.12f;
        float ridgeSeed = 7.0f;
    };

    OpenWorldSurface();
    explicit OpenWorldSurface(const Parameters& parameters);
    // Map-bounded construction for CappedCylinder: bakes the top-surface
    // column grid over mapBounds XZ at columnStep spacing (parallelized across
    // CPU threads) plus a conservative local slope bound, so the watertight
    // heightfield query is O(1) and the octree never traces the source sphere
    // field per column. Queries outside the grid keep the unchanged base field
    // and are clipped by the map-box intersection.
    OpenWorldSurface(const Parameters& parameters,
                     const BoundingBox& mapBounds,
                     float columnStep);

    // SignedDistanceFunction over the full 3D fBM field. Negative inside the
    // terrain (below the surface), positive above it. Infinite horizontally
    // and downward, like a terrain heightfield; clip it to a finite domain.
    float distance(const glm::vec3 &p) const override;
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;

    // Compatibility height-field query: returns the heightfield surface height
    // at (x, z). For a map-bounded CappedCylinder that is the interpolated
    // baked column grid; for Sphere and unbounded queries it traces the
    // topmost crossing of the sphere-lattice fBm field.
    float getHeightAt(float x, float z) const override;

    const Parameters& parameters() const { return params_; }

private:
    float sphereFieldDistance(const glm::vec3 &p) const;
    float cappedCylinderDistance(const glm::vec3 &p) const;
    float rawHeightAt(float x, float z) const;
    float openFieldMask(float x, float z) const;
    float ridgedMountainHeight(float x, float z) const;
    float finalizeTopHeight(float x, float z, float rawHeight) const;
    void bakeColumns(const BoundingBox &mapBounds, float columnStep);
    void bakeSlopeBounds();
    bool gridHeightAt(float x, float z, float &height) const;
    bool gridColumnAt(float x, float z, float &height, float &slope) const;

    Parameters params_;
    float cellSize_ = 4096.0f;
    float radiusScale_ = 0.5f;
    float gain_ = 0.5f;
    float smoothness_ = 0.3f;
    float inflation_ = 0.1f;
    int octaves_ = 16;

    // Optional baked top-surface grid for CappedCylinder (constructor with
    // map bounds). Empty when unbounded queries trace columns on demand.
    glm::vec2 gridMin_{0.0f};
    float gridStep_ = 0.0f;
    int gridWidth_ = 0;
    int gridHeight_ = 0;
    std::vector<float> gridHeights_;
    // Per-node upper bound on |grad H| in a neighborhood of the grid step
    // scaled probe radius. Used to scale the vertical heightfield gap into a
    // conservative lower bound on the 3D distance to the surface.
    std::vector<float> gridSlopeMax_;
    float gridProbeRadius_ = 0.0f;
};
