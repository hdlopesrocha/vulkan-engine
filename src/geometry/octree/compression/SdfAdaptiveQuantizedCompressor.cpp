#include "src/geometry/octree/compression/SdfAdaptiveQuantizedCompressor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

size_t sampleIndex(int x, int y, int z, int n) {
    return (static_cast<size_t>(z) * n + y) * n + x;
}

uint32_t bitAt(const std::vector<uint8_t>& bytes, size_t bitOffset, int bits) {
    uint32_t value = 0;
    for (int b = 0; b < bits; ++b) {
        const size_t pos = bitOffset + static_cast<size_t>(b);
        const uint32_t bit = (bytes[pos >> 3u] >> (pos & 7u)) & 1u;
        value |= bit << b;
    }
    return value;
}

void setBits(std::vector<uint8_t>& bytes, size_t bitOffset, int bits,
             uint32_t value) {
    for (int b = 0; b < bits; ++b) {
        const size_t pos = bitOffset + static_cast<size_t>(b);
        const uint8_t bit = static_cast<uint8_t>((value >> b) & 1u);
        if (bit)
            bytes[pos >> 3u] |= static_cast<uint8_t>(1u << (pos & 7u));
        else
            bytes[pos >> 3u] &= static_cast<uint8_t>(~(1u << (pos & 7u)));
    }
}

} // namespace

SdfAdaptiveQuantizedModel SdfAdaptiveQuantizedCompressor::encode(
    const SdfVolume& volume, const SdfCompressionConfig& config) {
    SdfAdaptiveQuantizedModel model;
    if (!volume.valid()) return model;
    const int n = volume.resolution();
    const size_t count = static_cast<size_t>(n) * n * n;
    float minValue = INFINITY, maxValue = -INFINITY;
    for (float v : volume.samples()) {
        if (!std::isfinite(v)) continue;
        minValue = std::min(minValue, v);
        maxValue = std::max(maxValue, v);
    }
    if (!std::isfinite(minValue) || !std::isfinite(maxValue)) return model;
    const float range = maxValue - minValue;
    const float target = config.maxSdfError > 0.0f
        ? std::min(config.maxSdfError, std::max(config.rmsErrorThreshold, 1.0e-5f))
        : 0.02f;
    std::vector<int> bitSteps;
    if (config.adaptiveQuantBits > 0) {
        bitSteps = {std::clamp(config.adaptiveQuantBits, 4, 16)};
    } else {
        bitSteps = {4, 6, 8, 10, 12, 14, 16};
    }
    int chosenI = static_cast<int>(bitSteps.size()) - 1;
    for (size_t ci = 0; ci < bitSteps.size(); ++ci) {
        const int bits = bitSteps[ci];
        if (range <= 0.0f) {
            chosenI = static_cast<int>(ci);
            break;
        }
        const uint32_t maxCode = (1u << bits) - 1u;
        const float step = range / static_cast<float>(maxCode);
        float maxErr = 0.0f;
        for (float v : volume.samples()) {
            if (!std::isfinite(v)) continue;
            long q = std::lround((v - minValue) / step);
            q = std::clamp<long>(q, 0, static_cast<long>(maxCode));
            const float recon = minValue + static_cast<float>(q) * step;
            maxErr = std::max(maxErr, std::abs(v - recon));
        }
        if (maxErr <= target || ci + 1u == bitSteps.size()) {
            chosenI = static_cast<int>(ci);
            break;
        }
    }
    const int bits = bitSteps[static_cast<size_t>(chosenI)];
    model.gridResolution = n;
    model.bits = bits;
    model.minValue = minValue;
    const uint32_t maxCode = (1u << bits) - 1u;
    model.step = range > 0.0f ? range / static_cast<float>(maxCode)
                              : std::max(1.0e-6f, target);
    model.packed.assign((count * static_cast<size_t>(bits) + 7u) / 8u, 0u);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float v = volume.at(x, y, z);
                long q = 0;
                if (std::isfinite(v) && range > 0.0f)
                    q = std::lround((v - minValue) / model.step);
                q = std::clamp<long>(q, 0, static_cast<long>(maxCode));
                setBits(model.packed,
                        sampleIndex(x, y, z, n) * static_cast<size_t>(bits),
                        bits, static_cast<uint32_t>(q));
            }
    return model;
}

uint32_t SdfAdaptiveQuantizedCompressor::decodeCode(
    const SdfAdaptiveQuantizedModel& model, size_t sampleIndexValue) {
    if (!model.valid()) return 0u;
    return bitAt(model.packed, sampleIndexValue * static_cast<size_t>(model.bits),
                 model.bits);
}

SdfVolume SdfAdaptiveQuantizedCompressor::reconstruct(
    const SdfAdaptiveQuantizedModel& model) {
    if (!model.valid()) return SdfVolume();
    const int n = model.gridResolution;
    SdfVolume out(n);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const uint32_t code = decodeCode(model, sampleIndex(x, y, z, n));
                out.at(x, y, z) = model.minValue +
                                  static_cast<float>(code) * model.step;
            }
    return out;
}

float SdfAdaptiveQuantizedCompressor::evaluate(
    const SdfAdaptiveQuantizedModel& model, const glm::vec3& local) {
    if (!model.valid()) return INFINITY;
    const int n = model.gridResolution;
    const glm::vec3 c = glm::clamp(local, glm::vec3(0.0f), glm::vec3(1.0f)) *
                        static_cast<float>(n - 1);
    const int x0 = std::clamp(static_cast<int>(std::floor(c.x)), 0, n - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(c.y)), 0, n - 1);
    const int z0 = std::clamp(static_cast<int>(std::floor(c.z)), 0, n - 1);
    const int x1 = std::min(x0 + 1, n - 1);
    const int y1 = std::min(y0 + 1, n - 1);
    const int z1 = std::min(z0 + 1, n - 1);
    const glm::vec3 f = c - glm::vec3(x0, y0, z0);
    const float wx[2] = {1.0f - f.x, f.x};
    const float wy[2] = {1.0f - f.y, f.y};
    const float wz[2] = {1.0f - f.z, f.z};
    const int ix[2] = {x0, x1};
    const int iy[2] = {y0, y1};
    const int iz[2] = {z0, z1};
    float acc = 0.0f;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                const size_t idx = sampleIndex(ix[i], iy[j], iz[k], n);
                const uint32_t code = decodeCode(model, idx);
                const float value = model.minValue +
                                    static_cast<float>(code) * model.step;
                acc += wx[i] * wy[j] * wz[k] * value;
            }
    return acc;
}
