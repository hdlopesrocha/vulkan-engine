#pragma once

// Pure policy configuration for Earth octree refinement. Cell sizes are metres
// in Earth-fixed coordinates; thresholds are projected screen-space error
// budgets in pixels. Region radii bound how much of the surface a tier may
// refine so the maximum-resolution tier never covers the whole Earth.
struct EarthLodSettings {
    float globalCellSizeMeters = 131072.0f;
    float regionalCellSizeMeters = 32768.0f;
    float localCellSizeMeters = 2048.0f;
    float maximumCellSizeMeters = 32.0f;

    float regionalRegionRadiusMeters = 131072.0f;
    float localRegionRadiusMeters = 16384.0f;
    float maximumRegionRadiusMeters = 1024.0f;

    float globalMaxProjectedPixels = 48.0f;
    float regionalMaxProjectedPixels = 20.0f;
    float localMaxProjectedPixels = 8.0f;
    float maximumMaxProjectedPixels = 3.0f;

    float verticalFovDegrees = 55.0f;
    float viewportHeightPixels = 720.0f;
    float tierHysteresis = 1.2f;

    // Alternative Level-B radius used by EarthRefinementPlanner when
    // pre-refining visible/predicted regions. Zero keeps the regional tier
    // radius above.
    float visibleRegionRadiusMeters = 131072.0f;

    bool isValid() const;
};
