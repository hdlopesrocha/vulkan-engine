#pragma once

// How atmospheric SDF repetitions are shaded:
//   Solid = sample the selected brush/material (texture arrays + scene lights)
//   Water = use the water surface response (water palette entry + Fresnel sky
//           reflection + wind/ripple normal)
// Mirrored into SkyUniform::atmSdfMotion.z.
enum class AtmosphericSdfSurfaceMode : int {
    Solid = 0,
    Water = 1,
};
