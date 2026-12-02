#include "OpenWorldSurface.hpp"

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>
#include <stb/stb_perlin.h>

namespace {

// IQ's landscape work is 2D noise over the ground plane; the heightmap SDF
// consumes the same y = f(x, z) field sampled at any column.
inline float noise2(const glm::vec2& p) {
    return stb_perlin_noise3(p.x, 0.0f, p.y, 0, 0, 0);
}

// Rotation (0.5 rad) applied to every octave. IQ's fBm article recommends
// detuning the octaves instead of stacking them on the same grid: rotating the
// domain keeps the features from sharing axes, which is what produces the
// diagonal ridges instead of a diamond/axis-aligned look. The sine/cosine are
// constexpr so the per-sample height evaluation (millions of columns during an
// octree build) never pays for transcendental functions.
constexpr float kOctaveCos = 0.8775825618903728f;  // cos(0.5)
constexpr float kOctaveSin = 0.4794255386042030f;  // sin(0.5)

// Highest value of the composed elevation (`elevation * land` at the end of
// getHeightAt) for the default octave/gain/warp/ridge parameters. Dividing by
// it gives the normalised 0..1 elevation used by the summit remap, so
// `peakHeight` is the actual summit altitude in metres instead of a scale
// factor. This was measured by sampling the default field (the global maximum
// is on the ridge at the normalised coordinates that correspond to
// ~(2151, 559) in the original 4096 m island). If the octave counts, gain,
// warpStrength or ridgeFrequency change, re-measure this constant; the terrain
// still works, but the summit moves off peakHeight.
constexpr float kCompositionPeak = 1.33853f;

// Small per-octave domain offset, same purpose as the rotation.
inline glm::vec2 octaveOffset(int octave) {
    const float f = static_cast<float>(octave);
    return glm::vec2(17.0f + 0.37f * f, 9.0f - 0.21f * f);
}

// Fractional Brownian motion in IQ's formulation (iquilezles.org/articles/fbm):
// each octave runs at `lacunarity` times the previous frequency and `gain`
// times its amplitude, where gain = 2^-H. Output is normalized to [-1, 1] so
// the composition below is independent of the octave count.
float fbm(glm::vec2 p, int octaves, float gain) {
    float sum = 0.0f;
    float amplitude = 1.0f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * noise2(p);
        norm += amplitude;
        // Rotate, then advance one octave (lacunarity 2, slightly detuned).
        const glm::vec2 rotated(kOctaveCos * p.x - kOctaveSin * p.y,
                                kOctaveSin * p.x + kOctaveCos * p.y);
        p = rotated * (2.0f + 0.013f * static_cast<float>(i)) + octaveOffset(i);
        amplitude *= gain;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

// Ridged multifractal: the same octave stack with each sample folded around
// zero (1 - |n|) and squared, so crests become sharp mountain ridges. The
// running `weight` (the previous ridge, doubled) is the multifractal feedback
// that keeps detail concentrated on the high ground instead of on the plains.
// Output is normalized to [0, 1].
float ridgedFbm(glm::vec2 p, int octaves, float gain) {
    float sum = 0.0f;
    float amplitude = 1.0f;
    float norm = 0.0f;
    float weight = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        float ridge = 1.0f - std::abs(noise2(p));
        ridge *= ridge;
        sum += amplitude * ridge * weight;
        norm += amplitude;
        weight = glm::clamp(2.0f * ridge, 0.0f, 1.0f);
        const glm::vec2 rotated(kOctaveCos * p.x - kOctaveSin * p.y,
                                kOctaveSin * p.x + kOctaveCos * p.y);
        p = rotated * (2.0f + 0.013f * static_cast<float>(i)) + octaveOffset(i);
        amplitude *= gain;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

} // namespace

float OpenWorldSurface::getHeightAt(float x, float z) const {
    const Parameters& parameters = params_;
    const float inverseFeatureSize =
        1.0f / std::max(parameters.featureSize, 1.0f);
    const glm::vec2 p(x * inverseFeatureSize, z * inverseFeatureSize);

    // ── IQ domain warping (iquilezles.org/articles/warp) ──
    // q = fbm(p), r = fbm(p + warp*q), then the terrain is fbm(p + warp*r).
    // The warp vector is built from two decorrelated fBm samples, per the
    // article (which uses a strength of 4; see `warpStrength`).
    const float warp = parameters.warpStrength;
    const glm::vec2 q(
        fbm(p, parameters.warpOctaves, parameters.gain),
        fbm(p + glm::vec2(5.2f, 1.3f), parameters.warpOctaves, parameters.gain));
    const glm::vec2 r(
        fbm(p + warp * q + glm::vec2(1.7f, 9.2f), parameters.warpOctaves,
            parameters.gain),
        fbm(p + warp * q + glm::vec2(8.3f, 2.8f), parameters.warpOctaves,
            parameters.gain));
    const glm::vec2 warped = p + warp * r;

    // Low-frequency continent shape and warped fBm detail. `base` is in
    // [-1, 1]; `plains` remaps it to the ground height variation.
    const float base = fbm(warped, parameters.terrainOctaves, parameters.gain);
    // Mountains run on the same warp, at a higher frequency, so their ranges
    // follow the valleys carved by the domain warp.
    const float ridges =
        ridgedFbm(warped * parameters.ridgeFrequency + glm::vec2(3.7f, 1.9f),
                  parameters.ridgeOctaves, parameters.gain);

    // ── Island mask ──
    // A radial falloff guarantees the open ocean meets the finite map clip
    // instead of the heightmap continuing into the clip walls. `coastWarp`
    // offsets the radius with the low-frequency field so the shoreline is a
    // set of bays and peninsulas rather than a circle.
    const float inverseExtent = 1.0f / std::max(parameters.extent, 1.0f);
    const float radial =
        glm::length(glm::vec2(x * inverseExtent, z * inverseExtent));
    const float coastWarp = 0.16f * base + 0.08f * (q.x + q.y);
    const float shore =
        1.0f - glm::smoothstep(0.62f, 1.02f, radial + coastWarp);

    // Two masks combine into the land/water field:
    //  - `island` is the outer coastline (ocean at the map edge),
    //  - `mainland` carves inland lakes and channels from the warped detail.
    const float island = glm::smoothstep(0.25f, 0.60f, shore);
    const float continent = glm::clamp(0.5f + 0.5f * base, 0.0f, 1.0f);
    const float mainland = glm::smoothstep(0.20f, 0.45f, continent);
    const float land = island * mainland;

    // ── Elevation ──
    // Plains rise gently with the fBm. Mountain ranges come from the *second*
    // warp pass (`r`), so they occupy distinct regions of the island instead of
    // raising every inland point; the land mask keeps them off the coast.
    const float plains = glm::clamp(0.5f + 0.5f * base, 0.0f, 1.0f);
    const float mountainRegion =
        glm::smoothstep(-0.20f, 0.35f, 0.7f * r.x + 0.5f * r.y);
    const float mountainMask =
        glm::smoothstep(0.50f, 0.90f, land) * mountainRegion;
    const float elevation =
        0.26f + 0.50f * plains + 0.80f * mountainMask * ridges;

    // The sea floor is flat; elevation is measured above it. Multiplying by
    // `land` keeps the field continuous across the waterline. The base term
    // keeps the original IQ relief (and therefore the LandBrush height bands);
    // the smoothstep adds the extra climb that turns only the ridged high
    // ground into a real 2048 m summit instead of lifting the whole island.
    const float shape = elevation * land;
    const float normalized =
        glm::clamp(shape / kCompositionPeak, 0.0f, 1.0f);
    const float summitBase = parameters.waterLevel + parameters.seaFloor +
                             kCompositionPeak * parameters.baseAmplitude;
    const float boostStart =
        glm::clamp(parameters.peakBoostStart, 0.0f, 0.999f);
    const float boost = (parameters.peakHeight - summitBase) *
                        glm::smoothstep(boostStart, 1.0f, normalized);
    return parameters.waterLevel + parameters.seaFloor +
           shape * parameters.baseAmplitude + boost;
}
