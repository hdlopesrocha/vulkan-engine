#pragma once
#include "HeightFunction.hpp"

// Open World landscape height field, following Inigo Quilez's approach to
// procedural terrain:
//
//   - fBm built the way his "fBm" article describes it (octave frequencies at
//     the lacunarity, amplitudes at the gain G = 2^-H). G = 0.5 (H = 1, the
//     "yellow noise" he measured on real mountain silhouettes) is the terrain
//     default, and every octave is rotated/detuned so the sum does not line up
//     with the noise lattice.
//   - Domain warping from his "warp" article: a first fBm pass q displaces the
//     domain, a second pass r displaces it again (f(p + warp*r)), which is what
//     turns plain fBm into coastlines, peninsulas and winding valleys.
//   - A ridged multifractal term for the mountain ranges, with the previous
//     octave's ridge weighting the next.
//
// The result is a pure y = f(x, z) height function, exactly the primitive his
// "raymarching terrains" article starts from. The SDF side reuses the engine's
// heightmap path: HeightMap samples this function into per-column height +
// normal, and HeightMapDistanceFunction turns that column sample into a signed
// distance (the same construction MainSceneLoader uses for its heightmap).
class OpenWorldSurface : public HeightFunction {
public:
    struct Parameters {
        // World-space frequency of the base fBm. One noise feature every
        // ~1/frequency world units before octaves/warping.
        float frequency = 1.0f / 1024.0f;
        // Half extent of the square island (world units, centred at origin).
        // The coastline mask falls off radially so the ocean stays inside the
        // finite map box instead of running into the clip walls.
        float extent = 4096.0f;
        // Height of the open-ocean floor, relative to waterLevel.
        float seaFloor = -300.0f;
        // Vertical scale of the land above the sea floor. The default keeps
        // the plains low enough to stay inside the LandBrush grass/sand bands
        // and leaves snow for the ridged peaks.
        float amplitude = 700.0f;
        // World y of the coastline (also the water plane height).
        float waterLevel = 0.0f;
        // Domain-warp displacement in noise units. IQ's warp article uses 4.0;
        // the default is slightly tamer so the 32 m tessellation frontier can
        // follow the cliffs without excessive octree subdivision.
        float warpStrength = 3.0f;
        // Ridged mountain frequency relative to the warped terrain field.
        float ridgeFrequency = 1.25f;
        // Octave counts: warp pairs, warped terrain, ridged mountains.
        int warpOctaves = 5;
        int terrainOctaves = 6;
        int ridgeOctaves = 6;
        // IQ's amplitude gain G = 2^-H. 0.5 is H = 1 (isotropic mountain
        // spectra); lower values smooth the terrain, higher values sharpen it.
        float gain = 0.5f;
    };

    OpenWorldSurface() = default;
    explicit OpenWorldSurface(const Parameters& parameters)
        : params_(parameters) {}

    float getHeightAt(float x, float z) const override;

private:
    Parameters params_;
};
