#pragma once

#include <cstdint>
#include <vector>

// Sparse 3D Haar wavelet representation. `levelOffsets` partitions the detail
// arrays into transform levels (transform level 0 = finest detail band; the
// highest transform level = coarsest detail band next to the coarse value).
// Coarse is always kept and is independently evaluable at LOD 0.
struct SdfWaveletModel {
    int gridResolution = 0;
    int levels = 0;
    float coarse = 0.0f;
    std::vector<uint32_t> levelOffsets; // levels + 1 entries
    std::vector<uint32_t> positions;
    std::vector<float> coefficients;

    bool valid() const {
        return gridResolution >= 2 && levels > 0 &&
               positions.size() == coefficients.size() &&
               levelOffsets.size() == static_cast<size_t>(levels + 1);
    }
    uint64_t memoryBytes() const {
        return sizeof(float) + levelOffsets.size() * sizeof(uint32_t) +
               positions.size() * (sizeof(uint32_t) + sizeof(float)) + 16u;
    }
};
