#pragma once

// Fog / scattering quality tier. Mirrored as the SkyUniform.atmosphereQuality
// uint (0/1/2) so the shaders can scale their sampling budget without a second
// uniform.
enum class AtmosphereQuality {
    Low = 0,    // analytic fog only: single cloud transmittance sample, no march
    Medium = 1, // 2-tap cloud-shadow quadrature through the fog
    High = 2    // 4-tap quadrature, full-tier cloud shadows, no LOD
};
