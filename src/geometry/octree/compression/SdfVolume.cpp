#include "src/geometry/octree/compression/SdfVolume.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

SdfVolume::SdfVolume(int resolution, float fill) : resolution_(std::max(0, resolution)) {
    if (resolution_ > 0)
        samples_.assign(static_cast<size_t>(resolution_) * resolution_ * resolution_, fill);
}

float& SdfVolume::at(int x, int y, int z) {
    return samples_[(static_cast<size_t>(z) * resolution_ + y) * resolution_ + x];
}

float SdfVolume::at(int x, int y, int z) const {
    return samples_[(static_cast<size_t>(z) * resolution_ + y) * resolution_ + x];
}

void SdfVolume::fill(float value) {
    std::fill(samples_.begin(), samples_.end(), value);
}

float SdfVolume::sample(const glm::vec3& local) const {
    if (!valid()) return INFINITY;
    const int n = resolution_;
    const glm::vec3 c = glm::clamp(local, glm::vec3(0.0f), glm::vec3(1.0f));
    const float gx = c.x * static_cast<float>(n - 1);
    const float gy = c.y * static_cast<float>(n - 1);
    const float gz = c.z * static_cast<float>(n - 1);
    const int x0 = std::clamp(static_cast<int>(std::floor(gx)), 0, n - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(gy)), 0, n - 1);
    const int z0 = std::clamp(static_cast<int>(std::floor(gz)), 0, n - 1);
    const int x1 = std::min(x0 + 1, n - 1);
    const int y1 = std::min(y0 + 1, n - 1);
    const int z1 = std::min(z0 + 1, n - 1);
    const float tx = gx - static_cast<float>(x0);
    const float ty = gy - static_cast<float>(y0);
    const float tz = gz - static_cast<float>(z0);
    const float wx[2] = {1.0f - tx, tx};
    const float wy[2] = {1.0f - ty, ty};
    const float wz[2] = {1.0f - tz, tz};
    const int ix[2] = {x0, x1};
    const int iy[2] = {y0, y1};
    const int iz[2] = {z0, z1};
    float acc = 0.0f;
    float wsum = 0.0f;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                const float v = at(ix[i], iy[j], iz[k]);
                if (!std::isfinite(v)) continue;
                const float w = wx[i] * wy[j] * wz[k];
                acc += v * w;
                wsum += w;
            }
    return wsum > 1.0e-8f ? acc / wsum : INFINITY;
}

void SdfVolume::resampleFrom(const SdfVolume& source) {
    if (!source.valid()) return;
    resolution_ = std::max(2, resolution_ > 0 ? resolution_ : source.resolution());
    samples_.assign(static_cast<size_t>(resolution_) * resolution_ * resolution_, 0.0f);
    for (int z = 0; z < resolution_; ++z)
        for (int y = 0; y < resolution_; ++y)
            for (int x = 0; x < resolution_; ++x) {
                const glm::vec3 p(static_cast<float>(x) / (resolution_ - 1),
                                  static_cast<float>(y) / (resolution_ - 1),
                                  static_cast<float>(z) / (resolution_ - 1));
                at(x, y, z) = source.sample(p);
            }
}

float SdfVolume::maxAbsFinite() const {
    float result = 0.0f;
    for (float v : samples_)
        if (std::isfinite(v)) result = std::max(result, std::abs(v));
    return result;
}

bool SdfVolume::hasSurface() const {
    bool neg = false, pos = false;
    for (float v : samples_) {
        if (!std::isfinite(v)) continue;
        if (v < 0.0f) neg = true;
        else pos = true;
        if (neg && pos) return true;
    }
    return false;
}

uint64_t SdfVolume::deterministicHash() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint32_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    mix(static_cast<uint32_t>(resolution_));
    for (float v : samples_) {
        float clean = std::isfinite(v) ? v : 0.0f;
        uint32_t bits = 0;
        std::memcpy(&bits, &clean, sizeof(bits));
        mix(bits);
    }
    return h;
}
