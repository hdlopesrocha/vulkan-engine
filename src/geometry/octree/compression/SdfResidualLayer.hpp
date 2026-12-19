#pragma once

#include <cstdint>
#include <vector>

// One sparse, quantized progressive residual layer on a grid of `resolution`
// samples per axis. Indices are (z*resolution*resolution + y*resolution + x)
// sorted ascending; values are int16 quantized by `quantum`.
struct SdfResidualLayer {
    int level = 0;
    int resolution = 0;
    float quantum = 0.0f;
    std::vector<uint32_t> indices;
    std::vector<int16_t> values;

    bool valid() const {
        return resolution >= 2 && indices.size() == values.size() && quantum > 0.0f;
    }
    uint64_t memoryBytes() const {
        return indices.size() * sizeof(uint32_t) +
               values.size() * sizeof(int16_t) + 16u;
    }
};
