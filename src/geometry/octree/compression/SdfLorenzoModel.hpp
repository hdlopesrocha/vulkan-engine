#pragma once

#include <cstdint>
#include <cmath>
#include <vector>

// 3D Lorenzo predictive lattice coding. The decoder reconstructs the lattice
// in x/y/z order using the 3D Lorenzo predictor
//   p = x1 + y1 + z1 - xy - xz - yz + xyz,
// adding a signed 16-bit residual scaled by `quantum`. The base value is
// stored verbatim at lattice index 0 so the predictor has a defined seed.
struct SdfLorenzoModel {
    int gridResolution = 0;
    float base = 0.0f;
    float quantum = 1.0f;
    std::vector<int16_t> residuals; // gridResolution^3, index 0 unused (0)

    bool valid() const {
        if (gridResolution < 2 || !std::isfinite(base) ||
            !std::isfinite(quantum) || quantum <= 0.0f) return false;
        const size_t count = static_cast<size_t>(gridResolution) *
                             static_cast<size_t>(gridResolution) *
                             static_cast<size_t>(gridResolution);
        return residuals.size() == count;
    }
    uint64_t memoryBytes() const {
        return residuals.size() * sizeof(int16_t) + 16u;
    }
};
