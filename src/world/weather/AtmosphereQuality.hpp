#pragma once

// Fog / scattering quality tier. Mirrored as the SkyUniform.atmosphereQuality
// uint (0/1/2/3) so the shaders can scale their sampling budget without a second
// uniform. The concrete budgets live in AtmosphereQualityProfile.
enum class AtmosphereQuality {
    Low = 0,     // compact LUT, analytic fog, 1 cloud-shadow tap, 1 local-fog tap
    Medium = 1,  // 2-tap cloud-shadow quadrature, 2 local-fog taps
    High = 2,    // 4-tap cloud-shadow quadrature, 4 local-fog taps
    Ultra = 3    // 6-tap quadrature, 6 local-fog taps, full cloud/LUT budgets
};
