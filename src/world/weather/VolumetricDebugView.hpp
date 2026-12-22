#pragma once

// Optional diagnostics rendered by the volumetric pass instead of the normal
// scene composite. Off leaves the normal composite unchanged.
enum class VolumetricDebugView {
    Off = 0,
    FinalVolumetricOutput,
    Density,
    SunlightVisibility,
    ShadowVisibility,
    ScatteringContribution,
    AccumulatedTransmittance,
    Count
};
