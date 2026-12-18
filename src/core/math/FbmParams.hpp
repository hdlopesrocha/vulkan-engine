#pragma once

// ── CPU mirror of the shared wind field's ambient fBm parameters ──────────
// The subset of weather::WindSettings -- the block VegetationRenderer
// re-exports as VegetationRenderer::WindSettings -- the ambient field reads;
// mirrors WindField.ambientA.w / ambientB / ambientC.
//
// Keep every default in sync with WindField.glsl.
namespace WindFieldCpu {

// FBM parameters consumed by windFbm3()/windAmbient() (WindFieldCpu.hpp).
struct FbmParams {
    float frequency = 0.002f;   // ambientB.x  first-octave spatial frequency (1/m)
    float lacunarity = 2.0f;    // ambientB.z  frequency gain per octave
    float gain = 0.5f;          // ambientB.w  amplitude gain per octave
    float amplitude = 16.0f;    // ambientC.x  peak wind speed (m/s)
    float vertical = 1.0f;      // ambientC.y  vertical component weight
    float seed = 0.0f;          // ambientC.z  domain offset
    float speed = 0.75f;        // ambientA.w  temporal evolution speed
    int octaves = 3;            // ambientB.y  1..6
};

} // namespace WindFieldCpu
