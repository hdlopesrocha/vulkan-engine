#include "src/geometry/octree/compression/SdfProgressiveCompressor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

size_t residualIndex(int x, int y, int z, int n) {
    return (static_cast<size_t>(z) * n + y) * n + x;
}

float lookupResidual(const SdfResidualLayer& layer, uint32_t index) {
    const auto it = std::lower_bound(layer.indices.begin(), layer.indices.end(), index);
    if (it == layer.indices.end() || *it != index) return 0.0f;
    const size_t offset = static_cast<size_t>(it - layer.indices.begin());
    return static_cast<float>(layer.values[offset]) * layer.quantum;
}

float sampleResidual(const SdfResidualLayer& layer, const glm::vec3& local) {
    if (!layer.valid()) return 0.0f;
    const int w = layer.resolution;
    const glm::vec3 c = glm::clamp(local, glm::vec3(0.0f), glm::vec3(1.0f));
    const float gx = c.x * static_cast<float>(w - 1);
    const float gy = c.y * static_cast<float>(w - 1);
    const float gz = c.z * static_cast<float>(w - 1);
    const int x0 = std::clamp(static_cast<int>(std::floor(gx)), 0, w - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(gy)), 0, w - 1);
    const int z0 = std::clamp(static_cast<int>(std::floor(gz)), 0, w - 1);
    const int x1 = std::min(x0 + 1, w - 1);
    const int y1 = std::min(y0 + 1, w - 1);
    const int z1 = std::min(z0 + 1, w - 1);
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
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                const uint32_t idx = static_cast<uint32_t>(
                    residualIndex(ix[i], iy[j], iz[k], w));
                acc += wx[i] * wy[j] * wz[k] * lookupResidual(layer, idx);
            }
    return acc;
}

} // namespace

SdfProgressiveModel SdfProgressiveCompressor::encode(const SdfVolume& volume,
                                                     int baseResolution,
                                                     int levels, float maxError) {
    SdfProgressiveModel model;
    if (!volume.valid()) return model;
    const int n = volume.resolution();
    int baseRes = std::clamp(baseResolution, 2, n);
    if (n >= 4) baseRes = std::min(baseRes, n / 2);
    int available = 0;
    for (int res = baseRes; res < n; res *= 2) ++available;
    const int layerCount = std::clamp(levels, 0, available);
    model.targetResolution = n;
    model.base = SdfVolume(baseRes);
    for (int z = 0; z < baseRes; ++z)
        for (int y = 0; y < baseRes; ++y)
            for (int x = 0; x < baseRes; ++x) {
                const glm::vec3 p(static_cast<float>(x) / (baseRes - 1),
                                  static_cast<float>(y) / (baseRes - 1),
                                  static_cast<float>(z) / (baseRes - 1));
                model.base.at(x, y, z) = volume.sample(p);
            }
    model.levels = 0;
    model.residualLayers.clear();
    for (int l = 1; l <= layerCount; ++l) {
        const int w = std::min(n, baseRes << l);
        if (w < 2) break;
        struct ResidualValue {
            float residual;
            uint32_t index;
        };
        std::vector<ResidualValue> values;
        values.reserve(static_cast<size_t>(w) * w * w);
        float maxAbs = 0.0f;
        for (int z = 0; z < w; ++z)
            for (int y = 0; y < w; ++y)
                for (int x = 0; x < w; ++x) {
                    const glm::vec3 p(static_cast<float>(x) / (w - 1),
                                      static_cast<float>(y) / (w - 1),
                                      static_cast<float>(z) / (w - 1));
                    const float original = volume.sample(p);
                    const float current = evaluate(model, p, l - 1);
                    const float residual = std::isfinite(original) && std::isfinite(current)
                        ? original - current : 0.0f;
                    maxAbs = std::max(maxAbs, std::abs(residual));
                    values.push_back({residual, static_cast<uint32_t>(
                        residualIndex(x, y, z, w))});
                }
        SdfResidualLayer layer;
        layer.level = l;
        layer.resolution = w;
        const float quantumFloor = std::max(1.0e-6f, maxError * 1.0e-4f);
        layer.quantum = std::max(quantumFloor, maxAbs / 32767.0f);
        for (const ResidualValue& v : values) {
            const long q = std::lround(v.residual / layer.quantum);
            if (q == 0) continue;
            layer.indices.push_back(v.index);
            layer.values.push_back(static_cast<int16_t>(
                std::clamp<long>(q, -32767, 32767)));
        }
        model.residualLayers.push_back(std::move(layer));
        model.levels = l;
    }
    return model;
}

float SdfProgressiveCompressor::evaluate(const SdfProgressiveModel& model,
                                         const glm::vec3& local, int maxLevel) {
    if (!model.valid()) return INFINITY;
    const int level = std::clamp(maxLevel, 0, model.levels);
    float value = model.base.sample(local);
    if (!std::isfinite(value)) return value;
    for (const SdfResidualLayer& layer : model.residualLayers) {
        if (layer.level > level) break;
        value += sampleResidual(layer, local);
    }
    return value;
}

SdfVolume SdfProgressiveCompressor::reconstruct(const SdfProgressiveModel& model,
                                                int maxLevel) {
    if (!model.valid()) return SdfVolume();
    const int n = model.targetResolution;
    SdfVolume out(n);
    const int level = std::clamp(maxLevel, 0, model.levels);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const glm::vec3 p(static_cast<float>(x) / (n - 1),
                                  static_cast<float>(y) / (n - 1),
                                  static_cast<float>(z) / (n - 1));
                out.at(x, y, z) = evaluate(model, p, level);
            }
    return out;
}
