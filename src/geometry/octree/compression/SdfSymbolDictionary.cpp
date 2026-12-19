#include "src/geometry/octree/compression/SdfSymbolDictionary.hpp"

#include <algorithm>
#include <array>
#include <cmath>

void SdfSymbolDictionary::clear() {
    symbols_.clear();
    descriptors_.clear();
    buckets_.clear();
    instances_.clear();
    errorSums_.clear();
    stats_ = SdfSymbolDictionaryStats{};
}

uint32_t SdfSymbolDictionary::addSymbol(const SdfVolume& canonical) {
    const uint32_t id = static_cast<uint32_t>(symbols_.size());
    symbols_.push_back(canonical);
    SdfGeometryDescriptor desc = SdfGeometryDescriptor::compute(canonical);
    descriptors_.push_back(desc);
    int32_t b0 = 0, b1 = 0, b2 = 0;
    desc.bucket(0.05f, b0, b1, b2);
    buckets_[SdfGeometryDescriptor::packBucket(b0, b1, b2)].push_back(id);
    instances_.push_back(0u);
    errorSums_.push_back(0.0);
    stats_.symbolCount = static_cast<uint32_t>(symbols_.size());
    stats_.symbolBytes = 0u;
    for (const SdfVolume& s : symbols_) stats_.symbolBytes += s.memoryBytes();
    return id;
}

int SdfSymbolDictionary::findBest(const SdfVolume& candidate, float tolerance,
                                  float* outMaxError, float* outRmsError) {
    if (!candidate.valid() || symbols_.empty()) return -1;
    const SdfGeometryDescriptor candDesc = SdfGeometryDescriptor::compute(candidate);
    int32_t cb0 = 0, cb1 = 0, cb2 = 0;
    candDesc.bucket(0.05f, cb0, cb1, cb2);
    const int radius = std::clamp(
        static_cast<int>(std::ceil(std::max(tolerance, 0.0f) / 0.05f)), 1, 10);
    int best = -1;
    float bestError = 1.0e30f;
    float bestRms = 0.0f;
    // Query the descriptor neighborhood around the quantized coarse bucket;
    // candidate search remains bucket-local rather than all-to-all.
    for (int dz = -radius; dz <= radius; ++dz)
        for (int dy = -radius; dy <= radius; ++dy)
            for (int dx = -radius; dx <= radius; ++dx) {
                ++stats_.bucketQueries;
                const uint64_t key = SdfGeometryDescriptor::packBucket(
                    cb0 + dx, cb1 + dy, cb2 + dz);
                const auto it = buckets_.find(key);
                if (it == buckets_.end()) continue;
                for (uint32_t id : it->second) {
                    ++stats_.candidateChecks;
                    float maxError = 0.0f, rms = 0.0f;
                    if (!geometriesMatch(candidate, symbols_[id], tolerance,
                                         &maxError, &rms)) continue;
                    if (maxError < bestError || (maxError == bestError && static_cast<int>(id) < best)) {
                        best = static_cast<int>(id);
                        bestError = maxError;
                        bestRms = rms;
                    }
                }
            }
    if (outMaxError) *outMaxError = best >= 0 ? bestError : 0.0f;
    if (outRmsError) *outRmsError = best >= 0 ? bestRms : 0.0f;
    return best;
}

void SdfSymbolDictionary::recordUse(uint32_t symbolId, float maxError) {
    if (symbolId >= symbols_.size()) return;
    instances_[symbolId] += 1u;
    errorSums_[symbolId] += std::max(0.0f, maxError);
    stats_.instanceCount += 1u;
    stats_.reuseCount = stats_.instanceCount > stats_.symbolCount
        ? stats_.instanceCount - stats_.symbolCount : 0u;
    stats_.symbolBytes = 0u;
    for (const SdfVolume& s : symbols_) stats_.symbolBytes += s.memoryBytes();
    stats_.maximumReconstructionError =
        std::max(stats_.maximumReconstructionError, std::max(0.0f, maxError));
    double totalError = 0.0;
    uint64_t totalCount = 0;
    for (size_t i = 0; i < symbols_.size(); ++i) {
        totalError += errorSums_[i];
        totalCount += instances_[i];
    }
    stats_.averageReconstructionError = totalCount > 0
        ? static_cast<float>(totalError / static_cast<double>(totalCount)) : 0.0f;
    stats_.instanceBytes = static_cast<uint64_t>(stats_.instanceCount) * 64u;
}

void SdfSymbolDictionary::invalidateStats() {
    stats_.symbolCount = static_cast<uint32_t>(symbols_.size());
    stats_.symbolBytes = 0;
    for (const SdfVolume& s : symbols_) stats_.symbolBytes += s.memoryBytes();
    stats_.instanceBytes = static_cast<uint64_t>(stats_.instanceCount) * 64u;
}

uint32_t SdfSymbolDictionary::instancesFor(uint32_t symbolId) const {
    if (symbolId >= instances_.size()) return 0u;
    return instances_[symbolId];
}

bool SdfSymbolDictionary::geometriesMatch(const SdfVolume& a, const SdfVolume& b,
                                          float tolerance, float* outMaxError,
                                          float* outRmsError) {
    if (!a.valid() || !b.valid()) return false;
    tolerance = std::max(tolerance, 0.0f);
    std::vector<glm::vec3> points;
    points.reserve(128);
    // Corners, face centers, edge centers, cell centers and adaptive interior
    // samples including points near the zero level set.
    for (int x = 0; x <= 2; ++x)
        for (int y = 0; y <= 2; ++y)
            for (int z = 0; z <= 2; ++z)
                points.emplace_back(x * 0.5f, y * 0.5f, z * 0.5f);
    points.emplace_back(0.5f, 0.5f, 0.5f);
    points.emplace_back(0.25f, 0.25f, 0.25f);
    points.emplace_back(0.75f, 0.75f, 0.75f);
    points.emplace_back(0.25f, 0.75f, 0.5f);
    points.emplace_back(0.75f, 0.25f, 0.5f);
    // Add adaptive samples around near-zero lattice positions of both volumes.
    auto addNearZero = [&](const SdfVolume& v) {
        const int step = std::max(1, v.resolution() / 4);
        for (int z = 0; z < v.resolution(); z += step)
            for (int y = 0; y < v.resolution(); y += step)
                for (int x = 0; x < v.resolution(); x += step) {
                    const float value = v.at(x, y, z);
                    if (std::isfinite(value) && std::abs(value) <= 0.25f) {
                        points.emplace_back(static_cast<float>(x) / (v.resolution() - 1),
                                            static_cast<float>(y) / (v.resolution() - 1),
                                            static_cast<float>(z) / (v.resolution() - 1));
                    }
                }
    };
    addNearZero(a);
    addNearZero(b);
    double sumSq = 0.0;
    float maxError = 0.0f;
    int count = 0;
    for (const glm::vec3& p : points) {
        const float va = a.sample(p);
        const float vb = b.sample(p);
        if (!std::isfinite(va) || !std::isfinite(vb)) continue;
        const float err = std::abs(va - vb);
        maxError = std::max(maxError, err);
        sumSq += static_cast<double>(err) * err;
        ++count;
    }
    if (count == 0) return false;
    const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(count)));
    if (outMaxError) *outMaxError = maxError;
    if (outRmsError) *outRmsError = rms;
    return maxError <= tolerance;
}
