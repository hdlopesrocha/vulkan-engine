#include "src/geometry/octree/compression/SdfGeometryDescriptor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
uint64_t fnvMix(uint64_t h, uint32_t bits) {
    h ^= bits;
    return h * 1099511628211ull;
}
int32_t quantize(float value, float step) {
    if (!std::isfinite(value)) return 0;
    step = std::max(step, 1.0e-4f);
    return static_cast<int32_t>(std::floor(value / step));
}
} // namespace

SdfGeometryDescriptor SdfGeometryDescriptor::compute(const SdfVolume& volume) {
    SdfGeometryDescriptor d;
    if (!volume.valid()) return d;
    const int n = volume.resolution();
    const int total = n * n * n;
    int negativeCount = 0, zeroNear = 0;
    glm::vec3 centroidSum(0.0f);
    glm::vec3 minNeg(1.0e30f), maxNeg(-1.0e30f);
    std::array<float, 8> octantNeg{};
    std::array<float, 8> octantCount{};
    float gradSum = 0.0f, gradSq = 0.0f, gradCount = 0.0f;
    float curvatureSum = 0.0f;
    std::array<float, 6> orient{};
    const float h = 1.0f / static_cast<float>(std::max(1, n - 1));
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float v = volume.at(x, y, z);
                if (!std::isfinite(v)) continue;
                const int oct = (x >= n / 2 ? 4 : 0) + (y >= n / 2 ? 2 : 0) +
                                (z >= n / 2 ? 1 : 0);
                octantCount[static_cast<size_t>(oct)] += 1.0f;
                if (v < 0.0f) {
                    ++negativeCount;
                    octantNeg[static_cast<size_t>(oct)] += 1.0f;
                    const glm::vec3 p(static_cast<float>(x) / (n - 1),
                                      static_cast<float>(y) / (n - 1),
                                      static_cast<float>(z) / (n - 1));
                    centroidSum += p;
                    minNeg = glm::min(minNeg, p);
                    maxNeg = glm::max(maxNeg, p);
                }
                if (std::abs(v) <= h * 2.0f) ++zeroNear;
                const int xm = std::max(0, x - 1), xp = std::min(n - 1, x + 1);
                const int ym = std::max(0, y - 1), yp = std::min(n - 1, y + 1);
                const int zm = std::max(0, z - 1), zp = std::min(n - 1, z + 1);
                const float gx = (volume.at(xp, y, z) - volume.at(xm, y, z)) /
                                 ((xp - xm) * h);
                const float gy = (volume.at(x, yp, z) - volume.at(x, ym, z)) /
                                 ((yp - ym) * h);
                const float gz = (volume.at(x, y, zp) - volume.at(x, y, zm)) /
                                 ((zp - zm) * h);
                if (std::isfinite(gx) && std::isfinite(gy) && std::isfinite(gz)) {
                    const glm::vec3 g(gx, gy, gz);
                    const float gl = glm::length(g);
                    gradSum += gl;
                    gradSq += gl * gl;
                    ++gradCount;
                    const float lap = std::abs(volume.at(xp, y, z) + volume.at(xm, y, z) +
                                               volume.at(x, yp, z) + volume.at(x, ym, z) +
                                               volume.at(x, y, zp) + volume.at(x, y, zm) -
                                               6.0f * v) / (h * h);
                    if (std::isfinite(lap)) curvatureSum += lap;
                    if (gl > 1.0e-5f && std::abs(v) <= h * 2.0f) {
                        const glm::vec3 gn = g / gl;
                        const float ax = std::abs(gn.x), ay = std::abs(gn.y), az = std::abs(gn.z);
                        if (ax >= ay && ax >= az) orient[gn.x >= 0.0f ? 0 : 1] += 1.0f;
                        else if (ay >= az) orient[gn.y >= 0.0f ? 2 : 3] += 1.0f;
                        else orient[gn.z >= 0.0f ? 4 : 5] += 1.0f;
                    }
                }
                if (x + 1 < n) {
                    const float vx = volume.at(x + 1, y, z);
                    if ((v < 0.0f) != (vx < 0.0f)) d.surfaceArea += h * h;
                }
                if (y + 1 < n) {
                    const float vy = volume.at(x, y + 1, z);
                    if ((v < 0.0f) != (vy < 0.0f)) d.surfaceArea += h * h;
                }
                if (z + 1 < n) {
                    const float vz = volume.at(x, y, z + 1);
                    if ((v < 0.0f) != (vz < 0.0f)) d.surfaceArea += h * h;
                }
            }
    d.occupancy = static_cast<float>(negativeCount) / static_cast<float>(total);
    d.zeroLevelFraction = static_cast<float>(zeroNear) / static_cast<float>(total);
    d.centroid = negativeCount > 0
        ? centroidSum / static_cast<float>(negativeCount) : glm::vec3(0.5f);
    if (negativeCount > 0) {
        d.proportions = maxNeg - minNeg;
    }
    d.gradientMean = gradCount > 0.0f ? gradSum / gradCount : 0.0f;
    const float meanSq = gradCount > 0.0f ? gradSq / gradCount : 0.0f;
    d.gradientVariance = std::max(0.0f, meanSq - d.gradientMean * d.gradientMean);
    d.curvatureEstimate = gradCount > 0.0f ? curvatureSum / gradCount : 0.0f;
    for (size_t i = 0; i < 6; ++i)
        d.orientationHistogram[i] = orient[i] / std::max(1.0f, static_cast<float>(zeroNear));
    for (size_t i = 0; i < 8; ++i)
        d.octantOccupancy[i] = octantCount[i] > 0.0f ? octantNeg[i] / octantCount[i] : 0.0f;
    size_t k = 0;
    d.values[k++] = d.occupancy;
    d.values[k++] = d.zeroLevelFraction;
    d.values[k++] = d.surfaceArea;
    d.values[k++] = d.gradientMean;
    d.values[k++] = d.gradientVariance;
    d.values[k++] = d.curvatureEstimate;
    for (int i = 0; i < 3; ++i) d.values[k++] = d.centroid[i];
    for (int i = 0; i < 3; ++i) d.values[k++] = d.proportions[i];
    for (int i = 0; i < 6; ++i) d.values[k++] = d.orientationHistogram[i];
    for (int i = 0; i < 8; ++i) d.values[k++] = d.octantOccupancy[i];
    while (k < d.values.size()) d.values[k++] = 0.0f;
    uint64_t hsh = 1469598103934665603ull;
    hsh = fnvMix(hsh, static_cast<uint32_t>(n));
    hsh = fnvMix(hsh, volume.deterministicHash() & 0xffffffffu);
    hsh = fnvMix(hsh, static_cast<uint32_t>(volume.deterministicHash() >> 32));
    d.signature = hsh;
    return d;
}

void SdfGeometryDescriptor::bucket(float tolerance, int32_t& b0, int32_t& b1,
                                   int32_t& b2) const {
    // Bucket descriptors use geometry-stable features: occupancy and the
    // negative-region centroid/extent. Resolution-dependent features (exact
    // surface area / zero-band fraction) are reserved for ranking and full
    // normalized geometry verification instead of bucket membership.
    const float occStep = std::max(tolerance, 0.05f);
    const float shapeStep = std::max(tolerance * 4.0f, 0.25f);
    b0 = quantize(occupancy, occStep);
    b1 = quantize(centroid.x, shapeStep);
    b2 = quantize(0.5f * (proportions.x + proportions.y), shapeStep);
}

uint64_t SdfGeometryDescriptor::packBucket(int32_t b0, int32_t b1, int32_t b2) {
    auto u = [](int32_t v) {
        return static_cast<uint64_t>(static_cast<uint32_t>(v) & 0x1fffffu);
    };
    return u(b0) | (u(b1) << 21u) | (u(b2) << 42u);
}

float SdfGeometryDescriptor::distance(const SdfGeometryDescriptor& other) const {
    float sum = 0.0f;
    for (size_t i = 0; i < values.size(); ++i) {
        const float d = values[i] - other.values[i];
        sum += d * d;
    }
    return std::sqrt(sum);
}
