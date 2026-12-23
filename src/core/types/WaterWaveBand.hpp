#pragma once

// One analytic Gerstner wave component of the spectral water field.
// Plain aggregate (trivially copyable, serialized raw inside WaterSettings).
struct WaterWaveBand {
    float wavelength = 512.0f;         // metres, crest spacing along propagation
    float amplitude = 1.0f;            // relative weight * layer Wave Height
    float speed = 32.0f;               // phase speed m/s (<= 0: deep-water dispersion)
    float steepness = 0.9f;            // Gerstner pinch Q [0, 0.92]
    float directionOffsetDeg = 0.0f;   // offset from the base wave direction
    float spread = 0.25f;              // directional half-angle (radians)
    float phase = 0.0f;                // phase offset (radians)
    float weight = 1.0f;               // environmental (wind/weather) response [0,2]
};
