#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

// Uniform adaptive scalar quantization over the local SDF lattice. The
// compressor chooses the smallest bit width (4..16) whose reconstructed error
// stays within the requested tolerance and stores a little-endian packed code
// stream plus `minValue`/`step` reconstruction parameters.
struct SdfAdaptiveQuantizedModel {
    int gridResolution = 0;
    int bits = 0; // 4..16
    float minValue = 0.0f;
    float step = 1.0f;
    std::vector<uint8_t> packed; // ceil(n^3 * bits / 8) bytes

    bool valid() const {
        if (gridResolution < 2 || bits < 4 || bits > 16) return false;
        if (!std::isfinite(minValue) || !std::isfinite(step) || step <= 0.0f)
            return false;
        const size_t count = static_cast<size_t>(gridResolution) *
                             static_cast<size_t>(gridResolution) *
                             static_cast<size_t>(gridResolution);
        const size_t expected = (count * static_cast<size_t>(bits) + 7u) / 8u;
        return packed.size() == expected;
    }
    uint64_t memoryBytes() const {
        return packed.size() + 16u;
    }
};
