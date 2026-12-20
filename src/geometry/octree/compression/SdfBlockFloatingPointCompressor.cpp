#include "src/geometry/octree/compression/SdfBlockFloatingPointCompressor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

int blocksPerAxis(int n, int bs) { return (n + bs - 1) / bs; }

size_t sampleIndex(int x, int y, int z, int n) {
    return (static_cast<size_t>(z) * n + y) * n + x;
}

size_t blockIndex(int x, int y, int z, int n, int bs) {
    const int nb = blocksPerAxis(n, bs);
    const int bx = x / bs, by = y / bs, bz = z / bs;
    return (static_cast<size_t>(bz) * nb + by) * nb + bx;
}

void buildScales(const SdfVolume& source, int n, int bs,
                 std::vector<float>& scales) {
    const int nb = blocksPerAxis(n, bs);
    scales.assign(static_cast<size_t>(nb) * nb * nb, 0.0f);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float v = source.at(x, y, z);
                if (!std::isfinite(v)) continue;
                float& scale = scales[blockIndex(x, y, z, n, bs)];
                scale = std::max(scale, std::abs(v));
            }
    for (float& scale : scales) {
        // Zero block keeps zero scale; decode returns 0. Use a tiny nonzero
        // resolution guard only for non-empty blocks.
        if (scale > 0.0f) scale = scale;
    }
}

void quantizeBlock(const SdfVolume& source, int n, int bs, int bits,
                   const std::vector<float>& maxAbs,
                   std::vector<float>& scales, std::vector<int16_t>& out16,
                   std::vector<uint8_t>& out8) {
    const int maxCode = bits == 8 ? 127 : 32767;
    scales.resize(maxAbs.size());
    for (size_t i = 0; i < maxAbs.size(); ++i)
        scales[i] = maxAbs[i] > 0.0f
            ? maxAbs[i] / static_cast<float>(maxCode) : 0.0f;
    const size_t count = static_cast<size_t>(n) * n * n;
    if (bits == 8) {
        out8.assign(count, 0);
        out16.clear();
        for (int z = 0; z < n; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t bi = blockIndex(x, y, z, n, bs);
                    const float scale = scales[bi];
                    const float v = source.at(x, y, z);
                    long q = 0;
                    if (scale > 0.0f && std::isfinite(v))
                        q = std::lround(v / scale);
                    q = std::clamp<long>(q, -127, 127);
                    out8[sampleIndex(x, y, z, n)] = static_cast<uint8_t>(
                        static_cast<int8_t>(q));
                }
    } else {
        out16.assign(count, 0);
        out8.clear();
        for (int z = 0; z < n; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t bi = blockIndex(x, y, z, n, bs);
                    const float scale = scales[bi];
                    const float v = source.at(x, y, z);
                    long q = 0;
                    if (scale > 0.0f && std::isfinite(v))
                        q = std::lround(v / scale);
                    q = std::clamp<long>(q, -32767, 32767);
                    out16[sampleIndex(x, y, z, n)] = static_cast<int16_t>(q);
                }
    }
}

float decodeCell(const SdfBlockFloatingPointModel& model, int x, int y, int z) {
    const int n = model.gridResolution;
    const size_t bi = blockIndex(x, y, z, n, model.blockSize);
    const float scale = model.blockScales[bi];
    const size_t si = sampleIndex(x, y, z, n);
    if (model.mantissaBits == 8) {
        return static_cast<float>(static_cast<int8_t>(model.mantissa8[si])) *
               scale;
    }
    return static_cast<float>(model.mantissa16[si]) * scale;
}

void measureError(const SdfVolume& original, const SdfBlockFloatingPointModel& model,
                  float& maxError) {
    maxError = 0.0f;
    const int n = original.resolution();
    for (int z = 0; z < n && z < model.gridResolution; ++z)
        for (int y = 0; y < n && y < model.gridResolution; ++y)
            for (int x = 0; x < n && x < model.gridResolution; ++x) {
                const float a = original.at(x, y, z);
                if (!std::isfinite(a)) continue;
                const float b = decodeCell(model, x, y, z);
                maxError = std::max(maxError, std::abs(a - b));
            }
}

} // namespace

SdfBlockFloatingPointModel SdfBlockFloatingPointCompressor::encode(
    const SdfVolume& volume, const SdfCompressionConfig& config) {
    SdfBlockFloatingPointModel model;
    if (!volume.valid()) return model;
    const int n = volume.resolution();
    const int bs = std::clamp(config.bfpBlockSize, 2, 8);
    const int nb = blocksPerAxis(n, bs);
    std::vector<float> maxAbs;
    buildScales(volume, n, bs, maxAbs);
    (void)nb;
    // Autodetect mantissa precision: try 8-bit first and accept it when the
    // requested tolerance is met, otherwise use 16-bit. An explicit config
    // value of 8 forces 8-bit; 16 forces 16-bit.
    const int firstBits = config.bfpMantissaBits == 8 ? 8 : 16;
    std::vector<int> candidates;
    if (config.bfpMantissaBits == 8) {
        candidates = {8};
    } else if (config.bfpMantissaBits == 16) {
        candidates = {16};
    } else {
        candidates = {8, 16};
    }
    const float target = config.maxSdfError > 0.0f
        ? std::min(config.maxSdfError, std::max(config.rmsErrorThreshold, 1.0e-5f))
        : 0.02f;
    for (int bits : candidates) {
        model.gridResolution = n;
        model.blockSize = bs;
        model.mantissaBits = bits;
        quantizeBlock(volume, n, bs, bits, maxAbs, model.blockScales,
                      model.mantissa16, model.mantissa8);
        float maxErr = 0.0f;
        measureError(volume, model, maxErr);
        if (maxErr <= target || bits == candidates.back()) break;
    }
    (void)firstBits;
    return model;
}

SdfVolume SdfBlockFloatingPointCompressor::reconstruct(
    const SdfBlockFloatingPointModel& model) {
    if (!model.valid()) return SdfVolume();
    const int n = model.gridResolution;
    SdfVolume out(n);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                out.at(x, y, z) = decodeCell(model, x, y, z);
    return out;
}

float SdfBlockFloatingPointCompressor::evaluate(
    const SdfBlockFloatingPointModel& model, const glm::vec3& local) {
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
            for (int i = 0; i < 2; ++i)
                acc += wx[i] * wy[j] * wz[k] *
                       decodeCell(model, ix[i], iy[j], iz[k]);
    return acc;
}
