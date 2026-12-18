#include "src/core/math/NoiseFieldCpu.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/math/TileablePerlinNoise.hpp"

namespace {

float wrapCoord(float v, uint32_t resolution) {
    float f = v - std::floor(v / static_cast<float>(resolution)) *
                      static_cast<float>(resolution);
    if (f < 0.0f) f += static_cast<float>(resolution);
    return f;
}

} // namespace

NoiseFieldCpu::NoiseFieldCpu(uint32_t resolution, uint32_t sliceCount,
                             uint32_t seed) {
    resolution_ = std::max(2u, resolution);
    sliceCount = std::max(1u, sliceCount);

    // Mirrors NoiseTextureLibrary::init exactly so the CPU distribution sees
    // the same masks as the GPU shader.
    TileablePerlinNoiseSettings base;
    base.resolution = resolution_;
    base.baseFrequency = 4;
    base.octaves = 4;
    base.persistence = 0.5f;
    base.lacunarity = 2.0f;
    base.seed = seed;
    slices_ = TileablePerlinNoise::generateSlices(base, sliceCount);
}

float NoiseFieldCpu::sample(uint32_t layer, float u, float v) const {
    if (slices_.empty()) return 0.5f;
    const std::vector<uint8_t>& slice = slices_[layer % slices_.size()];
    if (slice.size() != static_cast<size_t>(resolution_) * resolution_)
        return 0.5f;

    const float fx = wrapCoord(u, resolution_);
    const float fy = wrapCoord(v, resolution_);
    const uint32_t x0 = static_cast<uint32_t>(fx);
    const uint32_t y0 = static_cast<uint32_t>(fy);
    const uint32_t x1 = (x0 + 1u) % resolution_;
    const uint32_t y1 = (y0 + 1u) % resolution_;
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);

    auto at = [&](uint32_t x, uint32_t y) {
        return static_cast<float>(slice[static_cast<size_t>(y) * resolution_ + x]) *
               (1.0f / 255.0f);
    };
    const float a = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * tx;
    const float b = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * tx;
    return a + (b - a) * ty;
}
