#pragma once

#include <glm/glm.hpp>

#include "src/world/weather/AuroraType.hpp"

// Aurora authored in the Aurora tab and nested in SkySettings. `type` selects
// the pattern evaluated by shaders/includes/weather/Aurora.glsl:
//   Ifs                = GPU chaos-game IFS texture accumulated every frame by
//                        shaders/computation/weather/AuroraAccumulate.comp and
//                        AuroraResolve.comp (3-layer 256x256 RGBA32F, four
//                        coincident chains per bin, nonlinear twist and 5x5
//                        Gaussian glow), then sampled through binding 33;
//   RidgedNoise        = procedural ridged-fBm vertical curtains;
//   Plasma             = layered plasma bands and curtain ribs;
//   PlasmaVortex       = swirling plasma vortex;
//   VerticalVolumetric = ray-marched vertical volumetric curtains.
// All types share `coverage` (0..1 density threshold), `height` (normalised
// elevation top fade), `speed` (animation clock), `twist` (warp/turbulence
// strength), `glow` (soft halo weight), `intensity` and the low/high colours;
// `iterations` is only used by the IFS compute path. The shader fades the
// whole layer by sun elevation, so the block carries no day/night gate:
// `enabled` only toggles authoring, exactly like the moon and the stars.
struct AuroraSettings {
    bool enabled = false;           // master toggle; off skips compute and reproduces the baseline
    AuroraType type = AuroraType::Ifs; // pattern selector (SkyUniform::auroraType)
    float intensity = 1.0f;         // radiance multiplier
    float speed = 1.0f;             // animation / drift speed
    float coverage = 0.65f;         // 0..1 density threshold (higher = more)
    float height = 0.75f;           // 0..1 normalised elevation top fade
    float twist = 0.4f;             // IFS / plasma warp strength
    int iterations = 32;            // IFS chaos-game steps per sample chain (8..48)
    float glow = 0.35f;             // halo / volumetric softness weight (0..1)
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
