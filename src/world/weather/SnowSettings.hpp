#pragma once

#include <glm/glm.hpp>

namespace weather {

// Dynamic snow layer settings. Snow is never stored in the octree: the
// terrain shader adds a procedural snow SDF on top of the rendered surface.
// This block is the CPU-authored source the sky UBO uploads to both the
// raymarch field and the solid shading path.
//
// Temperature model (all values in degrees Celsius):
//   t(p) = temperatureC
//          - lapseRateCPerKm * (p.y - referenceAltitude) / 1000
//          + noise(p) * temperatureJitterC
// Snow appears around 0 C, reaches full coverage at freezeTempC and is gone
// above meltTempC. `slopeStart`/`slopeFull` are cos-angle thresholds on the
// upward normal: snow only sticks where the surface is flatter than a steep
// mountain face. `maxHeight` is the geometric SDF offset in metres.
struct SnowSettings {
    bool enabled = false;
    float amount = 0.0f;          // accumulation multiplier (0..~2)
    float temperatureC = 20.0f;   // air temperature at referenceAltitude
    float lapseRateCPerKm = 6.5f; // temperature drop with altitude
    float referenceAltitude = 0.0f;
    float maxHeight = 1.5f;       // max SDF offset (m)
    float meltTempC = 2.0f;       // no snow at/above this temperature
    float freezeTempC = -2.0f;    // complete coverage at/below this temperature
    float slopeStart = 0.35f;     // cos(angle) where snow starts to stick
    float slopeFull = 0.60f;      // cos(angle) for full snow (up to ~53 deg)
    float temperatureJitterC = 3.0f; // organic temperature noise amplitude
    float noiseScale = 0.008f;    // 1/m; smaller = larger organic patches
    glm::vec3 color = glm::vec3(0.93f, 0.95f, 1.0f);
    float roughness = 0.90f;
};

SnowSettings lerpSnow(const SnowSettings& from, const SnowSettings& to, float t);

} // namespace weather
