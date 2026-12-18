#pragma once

// Selectable aurora pattern. Every type shares the AuroraSettings controls
// (enabled, intensity, speed, coverage, height, twist, glow and low/high
// colours) and is evaluated by shaders/includes/weather/Aurora.glsl.
//   Ifs                = GPU chaos-game IFS texture (AuroraAccumulate/Resolve)
//   RidgedNoise        = procedural ridged-fBm vertical curtains
//   Plasma             = layered plasma bands / curtain ribs
//   PlasmaVortex       = swirling plasma vortex / spiral
//   VerticalVolumetric = ray-marched vertical volumetric curtains
// Mirrored into SkyUniform::auroraType (offset 484).
enum class AuroraType : int {
    Ifs = 0,
    RidgedNoise = 1,
    Plasma = 2,
    PlasmaVortex = 3,
    VerticalVolumetric = 4,
    Count
};

inline constexpr const char* kAuroraTypeNames[] = {
    "IFS Fractal", "Ridged Noise", "Plasma Curtain", "Plasma Vortex",
    "Vertical Volumetric"};
inline constexpr int kAuroraTypeCount = static_cast<int>(AuroraType::Count);
