#pragma once

// Pure policy configuration for lunar octree refinement. Cell sizes are metres
// in Moon-local coordinates; thresholds are projected screen-space error
// budgets in pixels. Region radii bound how much of the surface a local tier
// may refine so the maximum-resolution tier never covers the whole Moon.
struct MoonLodSettings {
    float globalCellSizeMeters = 131072.0f;
    float regionalCellSizeMeters = 32768.0f;
    float localCellSizeMeters = 4096.0f;
    float maximumCellSizeMeters = 32.0f;

    float regionalRegionRadiusMeters = 131072.0f;
    float localRegionRadiusMeters = 16384.0f;
    float maximumRegionRadiusMeters = 1024.0f;

    // Maximum projected size (pixels) of a leaf cell before a finer tier is
    // selected. Altitude thresholds are derived from these values, the
    // viewport height and the vertical field of view.
    float globalMaxProjectedPixels = 48.0f;
    float regionalMaxProjectedPixels = 20.0f;
    float localMaxProjectedPixels = 8.0f;
    float maximumMaxProjectedPixels = 3.0f;

    float verticalFovDegrees = 55.0f;
    float viewportHeightPixels = 720.0f;

    // Hysteresis applied to altitude thresholds when moving between tiers.
    // Prevents flicker when a camera hovers near a tier boundary.
    float tierHysteresis = 1.2f;

    bool isValid() const;
};
