#include "src/geometry/octree/compression/SdfLorenzoCompressor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

constexpr int kMaxLorenzoResolution = 8;

size_t idx3(int x, int y, int z, int n) {
    return (static_cast<size_t>(z) * n + y) * n + x;
}

float predict3d(const std::vector<float>& grid, int x, int y, int z, int n) {
    auto get = [&](int px, int py, int pz) -> float {
        if (px < 0 || py < 0 || pz < 0) return 0.0f;
        return grid[idx3(px, py, pz, n)];
    };
    return get(x - 1, y, z) + get(x, y - 1, z) + get(x, y, z - 1)
         - get(x - 1, y - 1, z) - get(x - 1, y, z - 1)
         - get(x, y - 1, z - 1) + get(x - 1, y - 1, z - 1);
}

SdfVolume limitedSource(const SdfVolume& volume, int n) {
    if (volume.resolution() == n) return volume;
    SdfVolume resampled(n);
    resampled.resampleFrom(volume);
    return resampled;
}


} // namespace

SdfLorenzoModel SdfLorenzoCompressor::encode(const SdfVolume& volume,
                                             const SdfCompressionConfig& config) {
    SdfLorenzoModel model;
    if (!volume.valid()) return model;
    const int n = std::min(volume.resolution(), kMaxLorenzoResolution);
    if (n < 2) return model;
    const SdfVolume source = limitedSource(volume, n);

    // First pass (unquantized) measures the residual dynamic range so the
    // int16 quantizer uses the full signed range without clipping.
    std::vector<float> ideal(static_cast<size_t>(n) * n * n, 0.0f);
    float maxResidual = 0.0f;
    float base = 0.0f;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float v = source.at(x, y, z);
                if (x == 0 && y == 0 && z == 0) base = v;
                const float pred = predict3d(ideal, x, y, z, n);
                const float residual = (x == 0 && y == 0 && z == 0)
                    ? 0.0f : v - pred;
                ideal[idx3(x, y, z, n)] = v;
                maxResidual = std::max(maxResidual, std::abs(residual));
            }
    const float target = config.maxSdfError > 0.0f
        ? std::min(config.maxSdfError, std::max(config.rmsErrorThreshold, 1.0e-5f))
        : 0.02f;
    float quantum = std::max(1.0e-7f, maxResidual / 32767.0f);
    // Respect very strict requested tolerances when the residual range is
    // small enough to keep the quantized stream near-exact.
    quantum = std::min(quantum, std::max(1.0e-7f, target * 0.25f));
    model.gridResolution = n;
    model.base = base;
    model.quantum = quantum;
    model.residuals.assign(static_cast<size_t>(n) * n * n, 0);

    std::vector<float> decoded(static_cast<size_t>(n) * n * n, 0.0f);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float v = source.at(x, y, z);
                const float pred = predict3d(decoded, x, y, z, n);
                const float residual = (x == 0 && y == 0 && z == 0)
                    ? 0.0f : v - pred;
                long q = std::lround(residual / quantum);
                q = std::clamp<long>(q, -32767, 32767);
                model.residuals[idx3(x, y, z, n)] = static_cast<int16_t>(q);
                decoded[idx3(x, y, z, n)] = (x == 0 && y == 0 && z == 0)
                    ? base : pred + static_cast<float>(q) * quantum;
            }
    return model;
}

std::vector<float> SdfLorenzoCompressor::decodeLattice(const SdfLorenzoModel& model) {
    std::vector<float> decoded;
    if (!model.valid()) return decoded;
    const int n = model.gridResolution;
    decoded.assign(static_cast<size_t>(n) * n * n, 0.0f);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const size_t i = idx3(x, y, z, n);
                if (x == 0 && y == 0 && z == 0) {
                    decoded[i] = model.base;
                    continue;
                }
                const float pred = predict3d(decoded, x, y, z, n);
                decoded[i] = pred + static_cast<float>(model.residuals[i]) *
                                     model.quantum;
            }
    return decoded;
}

SdfVolume SdfLorenzoCompressor::reconstruct(const SdfLorenzoModel& model) {
    const std::vector<float> lattice = decodeLattice(model);
    if (lattice.empty()) return SdfVolume();
    const int n = model.gridResolution;
    SdfVolume out(n);
    for (size_t i = 0; i < lattice.size(); ++i) out.samples()[i] = lattice[i];
    return out;
}

float SdfLorenzoCompressor::evaluate(const SdfLorenzoModel& model,
                                     const glm::vec3& local) {
    const SdfVolume volume = reconstruct(model);
    return volume.valid() ? volume.sample(local) : INFINITY;
}
