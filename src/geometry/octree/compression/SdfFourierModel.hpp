#pragma once

#include <cstdint>
#include <vector>

// Sparse 3D DCT-II (cosine Fourier) representation over a local [0,1]^3
// region. Frequencies pack (kx | ky<<6 | kz<<12); the basis is even-reflected
// at region boundaries so adjacent regions do not see periodic seams.
struct SdfFourierModel {
    int gridResolution = 0;
    int maxFrequency = 0;
    std::vector<uint16_t> frequencies;
    std::vector<float> coefficients;

    bool valid() const {
        return gridResolution >= 2 && frequencies.size() == coefficients.size();
    }
    uint64_t memoryBytes() const {
        return frequencies.size() * sizeof(uint16_t) +
               coefficients.size() * sizeof(float) + 16u;
    }
};
