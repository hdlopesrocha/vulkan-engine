#pragma once

#include <cstdint>
#include <vector>

// CPU mirror of the precomputed seamless noise array (src/geometry/procedural/NoiseTextureLibrary).
// Wraps bilinearly like the GPU sampler so the vegetation distribution and the
// unit tests evaluate exactly the same blend masks the terrain shader uses.
class NoiseFieldCpu {
public:
    static constexpr uint32_t kDefaultResolution = 256;
    static constexpr uint32_t kDefaultSliceCount = 8;

    NoiseFieldCpu() = default;
    NoiseFieldCpu(uint32_t resolution, uint32_t sliceCount, uint32_t seed = 1u);

    [[nodiscard]] bool valid() const { return !slices_.empty(); }
    [[nodiscard]] uint32_t resolution() const { return resolution_; }
    [[nodiscard]] uint32_t sliceCount() const { return static_cast<uint32_t>(slices_.size()); }

    // Bilinear, wrapping sample of one r8 slice, normalized to [0,1].
    [[nodiscard]] float sample(uint32_t layer, float u, float v) const;

private:
    uint32_t resolution_ = 0;
    std::vector<std::vector<uint8_t>> slices_;
};
