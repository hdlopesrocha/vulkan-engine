#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

// Block Floating Point lattice representation: one shared scale per cubic
// block and signed 8- or 16-bit mantissas per lattice sample. Block metadata
// is stored separately from the sample stream for cache-aware GPU decoding.
struct SdfBlockFloatingPointModel {
    int gridResolution = 0;
    int blockSize = 4;
    int mantissaBits = 16;
    std::vector<float> blockScales; // ceil(n/blockSize)^3 entries
    std::vector<uint8_t> mantissa8;  // used when mantissaBits == 8
    std::vector<int16_t> mantissa16; // used when mantissaBits == 16

    bool valid() const {
        if (gridResolution < 2 || blockSize < 1 || blockSize > 8) return false;
        if (mantissaBits != 8 && mantissaBits != 16) return false;
        const size_t sampleCount = static_cast<size_t>(gridResolution) *
                                   static_cast<size_t>(gridResolution) *
                                   static_cast<size_t>(gridResolution);
        const int blocksPerAxis =
            (gridResolution + blockSize - 1) / blockSize;
        const size_t blockCount = static_cast<size_t>(blocksPerAxis) *
                                  static_cast<size_t>(blocksPerAxis) *
                                  static_cast<size_t>(blocksPerAxis);
        if (blockScales.size() != blockCount) return false;
        for (float scale : blockScales)
            if (!std::isfinite(scale) || scale < 0.0f) return false;
        if (mantissaBits == 8)
            return mantissa8.size() == sampleCount && mantissa16.empty();
        return mantissa16.size() == sampleCount && mantissa8.empty();
    }
    uint64_t memoryBytes() const {
        const size_t samples = static_cast<size_t>(mantissa8.size()) +
                               static_cast<size_t>(mantissa16.size()) *
                                   sizeof(int16_t);
        return blockScales.size() * sizeof(float) + samples + 16u;
    }
};
