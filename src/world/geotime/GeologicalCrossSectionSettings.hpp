#pragma once

// Vertical cross-section sampling settings. World-space line start/end in XZ;
// elevation range 0 means use the state bounds. Width/height are pixels.
struct GeologicalCrossSectionSettings {
    float startX = -3200.0f;
    float startZ = 0.0f;
    float endX = 3200.0f;
    float endZ = 0.0f;
    float minElevationMeters = 0.0f;   // 0 = state lower bound
    float maxElevationMeters = 0.0f;   // 0 = state upper bound
    int widthPixels = 512;
    int heightPixels = 192;
    bool showWater = true;
    bool showSurfaceLine = true;
    bool showStructures = true;

    void sanitize();
};
