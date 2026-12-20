#include "src/geometry/octree/compression/SdfWaveletCompressor.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

size_t index3(int x, int y, int z, int n) {
    return (static_cast<size_t>(z) * n + y) * n + x;
}

void forwardHaarCube(std::vector<double>& grid, int n, int m) {
    const double inv = 1.0 / std::sqrt(2.0);
    const int half = m / 2;
    // x pass
    for (int z = 0; z < m; ++z)
        for (int y = 0; y < m; ++y)
            for (int x = 0; x < half; ++x) {
                const size_t i0 = index3(x, y, z, n);
                const size_t i1 = index3(x + half, y, z, n);
                const double a = grid[i0], b = grid[i1];
                grid[i0] = (a + b) * inv;
                grid[i1] = (a - b) * inv;
            }
    // y pass
    for (int z = 0; z < m; ++z)
        for (int x = 0; x < m; ++x)
            for (int y = 0; y < half; ++y) {
                const size_t i0 = index3(x, y, z, n);
                const size_t i1 = index3(x, y + half, z, n);
                const double a = grid[i0], b = grid[i1];
                grid[i0] = (a + b) * inv;
                grid[i1] = (a - b) * inv;
            }
    // z pass
    for (int y = 0; y < m; ++y)
        for (int x = 0; x < m; ++x)
            for (int z = 0; z < half; ++z) {
                const size_t i0 = index3(x, y, z, n);
                const size_t i1 = index3(x, y, z + half, n);
                const double a = grid[i0], b = grid[i1];
                grid[i0] = (a + b) * inv;
                grid[i1] = (a - b) * inv;
            }
}

void inverseHaarCube(std::vector<double>& grid, int n, int m) {
    const double inv = 1.0 / std::sqrt(2.0);
    const int half = m / 2;
    for (int y = 0; y < m; ++y)
        for (int x = 0; x < m; ++x)
            for (int z = 0; z < half; ++z) {
                const size_t i0 = index3(x, y, z, n);
                const size_t i1 = index3(x, y, z + half, n);
                const double a = grid[i0], b = grid[i1];
                grid[i0] = (a + b) * inv;
                grid[i1] = (a - b) * inv;
            }
    for (int z = 0; z < m; ++z)
        for (int x = 0; x < m; ++x)
            for (int y = 0; y < half; ++y) {
                const size_t i0 = index3(x, y, z, n);
                const size_t i1 = index3(x, y + half, z, n);
                const double a = grid[i0], b = grid[i1];
                grid[i0] = (a + b) * inv;
                grid[i1] = (a - b) * inv;
            }
    for (int z = 0; z < m; ++z)
        for (int y = 0; y < m; ++y)
            for (int x = 0; x < half; ++x) {
                const size_t i0 = index3(x, y, z, n);
                const size_t i1 = index3(x + half, y, z, n);
                const double a = grid[i0], b = grid[i1];
                grid[i0] = (a + b) * inv;
                grid[i1] = (a - b) * inv;
            }
}

struct WaveletDetail {
    int transformLevel = 0; // 0 = finest, levels-1 = coarsest
    uint32_t position = 0;
    float value = 0.0f;
    float magnitude = 0.0f;
};

void inverseWavelet(const SdfWaveletModel& model, int maxDetailLevel,
                    std::vector<double>& grid) {
    const int n = model.gridResolution;
    grid.assign(static_cast<size_t>(n) * n * n, 0.0);
    grid[0] = model.coarse;
    const int maxLevel = maxDetailLevel < 0 ? model.levels
        : std::clamp(maxDetailLevel, 0, model.levels);
    const int minTransformLevel = model.levels - maxLevel;
    for (int l = 0; l < model.levels; ++l) {
        if (l < minTransformLevel) continue;
        const uint32_t begin = model.levelOffsets[static_cast<size_t>(l)];
        const uint32_t end = model.levelOffsets[static_cast<size_t>(l + 1)];
        for (uint32_t i = begin; i < end; ++i)
            grid[model.positions[i]] = static_cast<double>(model.coefficients[i]);
    }
    for (int l = model.levels - 1; l >= 0; --l) {
        const int m = n >> l;
        inverseHaarCube(grid, n, m);
    }
}

} // namespace

SdfWaveletModel SdfWaveletCompressor::encode(const SdfVolume& volume,
                                             const SdfCompressionConfig& config) {
    SdfWaveletModel model;
    if (!volume.valid()) return model;
    int n = 1;
    while (n * 2 <= volume.resolution()) n *= 2;
    if (n < 2) n = 2;
    SdfVolume source(n);
    source.resampleFrom(volume);
    int levels = std::min(config.waveletLevels, 4);
    while (levels > 0 && (n >> levels) < 1) --levels;
    if (levels <= 0) levels = 1;
    model.gridResolution = n;
    model.levels = levels;
    std::vector<double> grid(static_cast<size_t>(n) * n * n);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float v = source.at(x, y, z);
                grid[index3(x, y, z, n)] = std::isfinite(v) ? v : 0.0;
            }
    for (int l = 0; l < levels; ++l)
        forwardHaarCube(grid, n, n >> l);
    model.coarse = static_cast<float>(grid[0]);

    std::vector<WaveletDetail> details;
    for (int l = 0; l < levels; ++l) {
        const int m = n >> l;
        const int half = m / 2;
        for (int z = 0; z < m; ++z)
            for (int y = 0; y < m; ++y)
                for (int x = 0; x < m; ++x) {
                    if (x < half && y < half && z < half) continue;
                    const size_t idx = index3(x, y, z, n);
                    const double v = grid[idx];
                    if (!std::isfinite(v) || std::abs(v) < 1.0e-12) continue;
                    WaveletDetail d;
                    d.transformLevel = l;
                    d.position = static_cast<uint32_t>(idx);
                    d.value = static_cast<float>(v);
                    d.magnitude = static_cast<float>(std::abs(v));
                    details.push_back(d);
                }
    }
    std::sort(details.begin(), details.end(),
              [](const WaveletDetail& a, const WaveletDetail& b) {
                  if (a.magnitude != b.magnitude) return a.magnitude > b.magnitude;
                  if (a.transformLevel != b.transformLevel)
                      return a.transformLevel < b.transformLevel;
                  return a.position < b.position;
              });

    const float threshold = std::max(config.waveletThreshold, 1.0e-7f);
    std::vector<uint8_t> selected(details.size(), 0);
    auto nearZero = [&](const WaveletDetail& d) {
        const int x = static_cast<int>(d.position % static_cast<uint32_t>(n));
        const int y = static_cast<int>((d.position / static_cast<uint32_t>(n)) % static_cast<uint32_t>(n));
        const int z = static_cast<int>(d.position / (static_cast<uint32_t>(n) * n));
        const glm::vec3 p(static_cast<float>(x + 0.5f) / n,
                          static_cast<float>(y + 0.5f) / n,
                          static_cast<float>(z + 0.5f) / n);
        const float v = source.sample(p);
        return std::isfinite(v) && std::abs(v) <= 0.20f;
    };
    for (size_t i = 0; i < details.size(); ++i) {
        const float scale = nearZero(details[i]) ? 0.35f : 1.0f;
        if (details[i].magnitude >= threshold * scale) selected[i] = 1;
    }

    auto buildModel = [&](const std::vector<uint8_t>& flags) {
        std::vector<WaveletDetail> chosen;
        for (size_t i = 0; i < details.size(); ++i)
            if (flags[i]) chosen.push_back(details[i]);
        std::sort(chosen.begin(), chosen.end(),
                  [](const WaveletDetail& a, const WaveletDetail& b) {
                      if (a.transformLevel != b.transformLevel)
                          return a.transformLevel < b.transformLevel;
                      return a.position < b.position;
                  });
        SdfWaveletModel out;
        out.gridResolution = n;
        out.levels = levels;
        out.coarse = model.coarse;
        out.levelOffsets.assign(static_cast<size_t>(levels + 1), 0u);
        size_t cursor = 0;
        for (int l = 0; l < levels; ++l) {
            out.levelOffsets[static_cast<size_t>(l)] = static_cast<uint32_t>(out.positions.size());
            while (cursor < chosen.size() && chosen[cursor].transformLevel == l) {
                out.positions.push_back(chosen[cursor].position);
                out.coefficients.push_back(chosen[cursor].value);
                ++cursor;
            }
        }
        out.levelOffsets[static_cast<size_t>(levels)] = static_cast<uint32_t>(out.positions.size());
        return out;
    };

    SdfWaveletModel current = buildModel(selected);
    auto maxErrorOf = [&](const SdfWaveletModel& candidate, float& maxError,
                          float& rmsError) {
        std::vector<double> recGrid;
        inverseWavelet(candidate, candidate.levels, recGrid);
        maxError = 0.0f;
        double sum = 0.0;
        size_t count = 0;
        for (int z = 0; z < n; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t idx = index3(x, y, z, n);
                    const double orig = source.at(x, y, z);
                    if (!std::isfinite(orig)) continue;
                    const double d = orig - recGrid[idx];
                    maxError = std::max(maxError, static_cast<float>(std::abs(d)));
                    sum += d * d;
                    ++count;
                }
        rmsError = count > 0 ? static_cast<float>(std::sqrt(sum / count)) : 0.0f;
    };
    float maxErr = 0.0f, rmsErr = 0.0f;
    maxErrorOf(current, maxErr, rmsErr);
    const float maxTarget = std::max(config.maxSdfError, 1.0e-6f);
    const float rmsTarget = std::max(config.rmsErrorThreshold, 1.0e-6f);
    size_t added = 0;
    for (size_t i = 0; i < details.size() &&
                       (maxErr > maxTarget || rmsErr > rmsTarget); ++i) {
        if (selected[i]) continue;
        selected[i] = 1;
        ++added;
        if (added % 8u == 0u || i + 1u == details.size()) {
            current = buildModel(selected);
            maxErrorOf(current, maxErr, rmsErr);
        }
    }
    if (added % 8u != 0u) current = buildModel(selected);
    // Redundant-detail pruning: the threshold pass can retain more weak
    // details than the actual error budget requires. Binary-search the count
    // of weakest selected details that can be dropped while preserving both
    // max and RMS limits.
    if (config.waveletPruneRedundant) {
        std::vector<size_t> weakest;
        for (size_t i = details.size(); i > 0; --i)
            if (selected[i - 1]) weakest.push_back(i - 1);
        if (!weakest.empty()) {
            auto passes = [&](const std::vector<uint8_t>& flags) {
                SdfWaveletModel candidate = buildModel(flags);
                float eMax = 0.0f, eRms = 0.0f;
                maxErrorOf(candidate, eMax, eRms);
                return eMax <= maxTarget && eRms <= rmsTarget;
            };
            size_t lo = 0u, hi = weakest.size();
            std::vector<uint8_t> best = selected;
            while (lo < hi) {
                const size_t mid = (lo + hi + 1u) / 2u;
                std::vector<uint8_t> trial = selected;
                for (size_t i = 0; i < mid; ++i) trial[weakest[i]] = 0u;
                if (passes(trial)) {
                    best = std::move(trial);
                    lo = mid;
                } else {
                    hi = mid - 1u;
                }
            }
            if (lo > 0u) {
                selected = std::move(best);
                current = buildModel(selected);
            }
        }
    }
    return current;
}

SdfVolume SdfWaveletCompressor::reconstruct(const SdfWaveletModel& model,
                                            int maxDetailLevel) {
    if (!model.valid()) return SdfVolume();
    std::vector<double> grid;
    inverseWavelet(model, maxDetailLevel, grid);
    SdfVolume out(model.gridResolution);
    for (int z = 0; z < model.gridResolution; ++z)
        for (int y = 0; y < model.gridResolution; ++y)
            for (int x = 0; x < model.gridResolution; ++x)
                out.at(x, y, z) = static_cast<float>(
                    grid[index3(x, y, z, model.gridResolution)]);
    return out;
}

float SdfWaveletCompressor::evaluate(const SdfWaveletModel& model,
                                     const glm::vec3& local,
                                     int maxDetailLevel) {
    const SdfVolume volume = reconstruct(model, maxDetailLevel);
    return volume.valid() ? volume.sample(local) : INFINITY;
}
