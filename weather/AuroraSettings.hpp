#pragma once

#include <glm/glm.hpp>

// Aurora authored in the Aurora tab and nested in SkySettings. While `enabled`,
// the GPU accumulates the IFS-fractal density every frame with chaos-game
// compute passes (shaders/computation/weather/AuroraAccumulate.comp and
// AuroraResolve.comp) into a 3-layer 256x256 RGBA32F texture with four
// coincident sample chains per bin: each chain runs `iterations` steps over
// four determinant-weighted affine contractions (sum |det| ~0.50), applies the
// nonlinear `twist` rotation, carries a base-4 address for colour, and
// atomically accumulates density and address after a burn-in of
// max(1, iterations/4) steps. The resolve pass normalises density by
// samples*4, applies a 3x3 density smoothing, thresholds it by `coverage`
// ((1-coverage)*2.5), blends the 5x5 Gaussian halo weighted by `glow` and
// stores R = display brightness, G = average address. The sky shaders sample the per-frame layer selected by
// `SkyUniform::auroraFrame` through binding 33:
// shaders/includes/weather/Aurora.glsl maps the view direction to IFS plane
// coordinates, mixes `colorLow` (green lower curtain) to `colorHigh` (violet
// upper address) by address and elevation, multiplies by density * `intensity`
// and fades the horizon and everything above `height`. `speed` scales the
// drift/twist animation clock; `enabled` off skips the compute dispatch and
// reproduces the baseline.
//
// The shader fades the whole layer by sun elevation, so the block carries no
// day/night gate: `enabled` only toggles authoring, exactly like the moon and
// the stars.
struct AuroraSettings {
    bool enabled = false;           // master toggle; off skips compute and reproduces the baseline
    float intensity = 1.0f;         // radiance multiplier
    float speed = 1.0f;             // IFS twist / drift animation speed
    float coverage = 0.65f;         // 0..1 density threshold (higher = more)
    float height = 0.75f;           // 0..1 normalised elevation top fade
    float twist = 0.4f;             // IFS nonlinear twist rotation strength
    int iterations = 32;            // chaos-game steps per sample chain (8..48)
    float glow = 0.35f;             // 5x5 Gaussian halo weight (0..1)
    glm::vec3 colorLow = glm::vec3(0.16f, 1.0f, 0.45f);   // green lower curtain
    glm::vec3 colorHigh = glm::vec3(0.45f, 0.25f, 0.95f); // violet high address
};

namespace weather {

// Component-wise blend used by WeatherSystem transitions. The flag switches at
// the halfway point; `iterations` is rounded and clamped to 8..48 so a hand
// edited out-of-range palette value cannot leave the authored bounds.
AuroraSettings lerpAurora(const AuroraSettings& from, const AuroraSettings& to,
                          float t);

} // namespace weather
