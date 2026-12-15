#pragma once

#include <glm/glm.hpp>

// Aurora authored in the Aurora tab and nested in SkySettings. The curtain is
// drawn over the night sky by the IFS "flame" in shaders/includes/weather/
// Aurora.glsl: `iterations` chaos-game steps over four affine transforms (plus
// the nonlinear `twist`) form an address-coloured orbit that is splatted as
// anisotropic vertical streaks, thresholded by `coverage` and faded above
// `height`. `colorLow` and `colorHigh` are the green lower curtain and violet
// upper address, `glow` adds the soft halo and `intensity` is the radiance
// multiplier. `speed` scales the drift/twist animation clock.
//
// The shader fades the whole layer by sun elevation, so the block carries no
// day/night gate: `enabled` only toggles authoring, exactly like the moon and
// the stars.
struct AuroraSettings {
    bool enabled = false;           // master toggle; off reproduces the baseline
    float intensity = 1.0f;         // radiance multiplier
    float speed = 1.0f;             // IFS twist / drift animation speed
    float coverage = 0.65f;         // 0..1 density threshold (higher = more)
    float height = 0.75f;           // 0..1 normalised elevation top fade
    float twist = 0.4f;             // IFS twist deformation strength
    int iterations = 32;            // IFS chaos-game iterations (8..48)
    float glow = 0.35f;             // soft halo contribution (0..1)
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
