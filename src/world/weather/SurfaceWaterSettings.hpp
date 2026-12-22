#pragma once

#include <glm/glm.hpp>

namespace weather {

// Tuning for the sparse GPU surface-water simulation and wet-material
// response (owned live by WeatherSystem; also drives/overrides through the
// Weather UI). Wetness and standing-water depth are separate fields; the
// puddle controls below only parameterise the continuous simulation/shading
// curves, never hard thresholds or placed puddle objects.
struct SurfaceWaterSettings {
    bool enabled = true;
    // Simulation grid resolution in metres per water cell (0.5..4.0).
    float cellSize = 1.0f;
    // Physics (metres/seconds scaled so the defaults are stable at 30-60 fps).
    float accumulationRate = 1.0f;  // rain -> depth scaling (0..8)
    float evaporationRate = 0.004f; // explicit evaporation (0..0.2)
    float drainageRate = 0.002f;    // explicit steep-surface drainage
    float retention = 0.65f;        // flat-ground retention capacity 0..1
    float runoff = 1.0f;            // excess/slope redistribution gain
    float flowResistance = 0.35f;   // inverse flow conductance (0.05..2)
    float puddleThreshold = 0.004f; // standing-depth shading scale in metres
    float puddleSensitivity = 1.0f; // 0.2..4 visual puddle coverage ramp
    float rippleIntensity = 1.0f;   // 0..3
    float rippleDamping = 1.5f;     // 1/s ripple energy decay
    float wetnessResponse = 1.0f;   // 0..3 wet-film accumulation multiplier
    float wetnessDryingRate = 0.12f;// 1/s wet-film drying
    float wetnessCapacity = 1.0f;   // maximum wetness saturation
    float maxDepth = 0.35f;         // safety/clamp capacity in metres
    float windExposure = 1.0f;      // wind/turbulence effect on evaporation/ripples
    int tileCells = 16;             // cells per sparse tile edge (8..32)
    int poolTilesX = 16;            // toroidal tile pool dimensions
    int poolTilesZ = 16;
};

void clampSurfaceWaterSettings(SurfaceWaterSettings& s);

// Smooth approach of live tuning fields toward target values (condition
// changes and automatic weather).
void approachSurfaceWaterSettings(SurfaceWaterSettings& current,
                                  const SurfaceWaterSettings& target,
                                  float dtSeconds, float tauSeconds);

} // namespace weather
