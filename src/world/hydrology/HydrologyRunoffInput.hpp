#pragma once

#include <cmath>
#include <glm/glm.hpp>
#include <vector>

// Optional climate-derived precipitation/snowmelt/soil-moisture grid supplied
// to HydrologyField. All values are normalized deterministic model inputs
// (not calibrated measurements) sampled on the hydrology grid. Disabled/empty
// input leaves the Phase 5 hydrology behavior exact.
struct HydrologyRunoffInput {
    bool enabled = false;
    float strength = 0.65f; // [0,1] blend strength into hydrology runoff
    int gridWidth = 0;
    int gridHeight = 0;
    float cellStepMeters = 1.0f;
    glm::vec2 originXZ{0.0f, 0.0f};
    // Normalized [0,1] per-cell inputs (row-major, same grid as hydrology).
    std::vector<float> rainRunoff;
    std::vector<float> snowmeltRunoff;
    std::vector<float> soilMoisture;

    bool valid() const {
        if (!enabled || gridWidth < 2 || gridHeight < 2 ||
            !(cellStepMeters > 0.0f) || !std::isfinite(originXZ.x) ||
            !std::isfinite(originXZ.y))
            return false;
        const std::size_t count =
            static_cast<std::size_t>(gridWidth) *
            static_cast<std::size_t>(gridHeight);
        return rainRunoff.size() == count &&
               snowmeltRunoff.size() == count &&
               soilMoisture.size() == count;
    }
};
