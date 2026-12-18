#pragma once

// Mask noise mode for atmospheric SDF repetitions. The mask is evaluated at
// each lattice cell and controls whether that repetition is gated in and how
// strongly it is scaled, producing sparse blobs of SDF shapes.
//   Disabled     = all repetitions, full scale (baseline)
//   Perlin       = smooth 3D fBm coverage
//   RidgedPerlin = ridged multifractal coverage (sharp ridge-defined blobs)
// Mirrored into SkyUniform::atmSdfMask.x.
enum class AtmosphericSdfMaskMode : int {
    Disabled = 0,
    Perlin = 1,
    RidgedPerlin = 2,
};
