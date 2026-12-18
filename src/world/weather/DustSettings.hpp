#pragma once

#include <glm/glm.hpp>

namespace weather {

// Procedural ground flying-dust layer. The density field is a volumetric 3D
// noise volume (fBm octaves, turbulence/ridged mixing and animated domain
// warping) confined to a ground-hugging layer of `height` metres above
// `baseHeight`. It is driven by the shared wind velocity field (no particles):
// wind direction/speed advect the noise domain and the host integrates the
// shared-wind drift into the sky UBO. The post-process composite ray marches
// the volume before the atmosphere so fog applies to the dust.
//
// `enabled` is the master toggle and defaults off, preserving the baseline
// renderer. This block is copied into weather::State, blended by
// `WeatherSystem` transitions and owned live as `WeatherSystem::dust_` (same
// pattern as SnowSettings) so the sky renderer can keep a stable pointer.
struct DustSettings {
    bool enabled = false;               // master toggle; default off preserves baseline
    float density = 0.35f;              // extinction multiplier (0..2)
    float coverage = 0.5f;              // 0..1 noise threshold/density coverage
    float height = 45.0f;               // ground layer thickness (m)
    float baseHeight = 0.0f;            // ground reference altitude / world Y (m)
    float noiseScale = 0.018f;          // 3D noise frequency (1/m)
    int octaves = 3;                    // fBm/turbulence octaves (1..6)
    float turbulence = 0.55f;           // 0..1 turbulence/ridged mixing
    float domainWarp = 0.65f;           // animated domain-warp amplitude (0..4)
    float windResponse = 1.0f;          // shared-wind speed/direction gain (0..4)
    float speed = 1.0f;                 // dust animation/warp speed multiplier (0..5)
    int steps = 20;                     // raymarch steps (8..64)
    float maxDistance = 350.0f;         // raymarch reach cap (m)
    float brightness = 1.0f;            // scattered radiance multiplier (0..3)
    glm::vec3 color = glm::vec3(0.72f, 0.62f, 0.46f); // dust albedo/tint
};

DustSettings lerpDust(const DustSettings& from, const DustSettings& to, float t);

} // namespace weather
