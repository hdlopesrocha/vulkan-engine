#include "src/geometry/octree/compression/SdfErrorEvaluator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace {

glm::vec3 gradientOf(const SdfVolume& volume, const glm::vec3& local,
                     float characteristicScale) {
    const float h = std::min(1.0f / static_cast<float>(std::max(2, volume.resolution())),
                             1.0e-2f) / std::max(characteristicScale, 1.0e-6f) *
                    characteristicScale;
    const float step = std::max(h, 1.0e-4f);
    const float fx1 = volume.sample(local + glm::vec3(step, 0, 0));
    const float fx0 = volume.sample(local - glm::vec3(step, 0, 0));
    const float fy1 = volume.sample(local + glm::vec3(0, step, 0));
    const float fy0 = volume.sample(local - glm::vec3(0, step, 0));
    const float fz1 = volume.sample(local + glm::vec3(0, 0, step));
    const float fz0 = volume.sample(local - glm::vec3(0, 0, step));
    return glm::vec3((fx1 - fx0) / (2.0f * step),
                     (fy1 - fy0) / (2.0f * step),
                     (fz1 - fz0) / (2.0f * step));
}

} // namespace

SdfErrorBounds SdfErrorEvaluator::evaluate(const SdfVolume& original,
                                           const SdfVolume& reconstructed,
                                           const SdfCompressionConfig& config,
                                           float characteristicScale) {
    SdfErrorBounds bounds;
    if (!original.valid() || !reconstructed.valid()) return bounds;
    characteristicScale = std::max(characteristicScale, 1.0e-6f);
    const int density = std::clamp(config.samplingDensity, 4, 32);
    const int n = std::max(2, density);
    std::vector<glm::vec3> samples;
    samples.reserve(static_cast<size_t>(n) * n * n + 64u);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                samples.emplace_back(static_cast<float>(x) / (n - 1),
                                     static_cast<float>(y) / (n - 1),
                                     static_cast<float>(z) / (n - 1));
    // Adaptive interior probes: centers, face centers and near-zero samples.
    samples.emplace_back(0.5f, 0.5f, 0.5f);
    for (int axis = 0; axis < 3; ++axis) {
        for (int sign = 0; sign < 2; ++sign) {
            glm::vec3 p(0.5f);
            p[axis] = sign ? 0.75f : 0.25f;
            samples.push_back(p);
        }
    }
    const int on = original.resolution();
    const int stride = std::max(1, on / 4);
    for (int z = 0; z < on; z += stride)
        for (int y = 0; y < on; y += stride)
            for (int x = 0; x < on; x += stride) {
                const float v = original.at(x, y, z);
                if (std::isfinite(v) && std::abs(v) <= 0.25f * characteristicScale) {
                    samples.emplace_back(static_cast<float>(x) / (on - 1),
                                         static_cast<float>(y) / (on - 1),
                                         static_cast<float>(z) / (on - 1));
                }
            }
    // Deterministic interior hash probes catch localized adaptive/quantization
    // errors between the regular grid planes without random test flakiness.
    uint32_t hashState = 0x9E3779B9u;
    auto nextUnit = [&hashState]() {
        hashState ^= hashState << 13u;
        hashState ^= hashState >> 17u;
        hashState ^= hashState << 5u;
        return static_cast<float>(hashState & 0xFFFFu) / 65535.0f;
    };
    for (int i = 0; i < 64; ++i)
        samples.emplace_back(nextUnit(), nextUnit(), nextUnit());

    float maxError = 0.0f;
    float surfaceError = 0.0f;
    double sumSq = 0.0;
    size_t count = 0;
    float maxDisplacement = 0.0f;
    float maxNormalDeviation = 0.0f;
    bool haveNormal = false;
    for (const glm::vec3& p : samples) {
        const float a = original.sample(p);
        const float b = reconstructed.sample(p);
        if (!std::isfinite(a) || !std::isfinite(b)) continue;
        const float err = std::abs(a - b);
        maxError = std::max(maxError, err);
        sumSq += static_cast<double>(err) * err;
        ++count;
        const float surfaceWeight = 1.0f / (1.0f + 8.0f * std::abs(a) / characteristicScale);
        surfaceError = std::max(surfaceError, err * surfaceWeight);
        if (std::abs(a) <= 0.30f * characteristicScale ||
            std::abs(b) <= 0.30f * characteristicScale) {
            const glm::vec3 gCompressed = gradientOf(reconstructed, p, characteristicScale);
            const float lc = glm::length(gCompressed);
            if (lc > 1.0e-3f) {
                maxDisplacement = std::max(maxDisplacement,
                    std::abs(a - b) / lc * characteristicScale);
            }
        }
        if (std::abs(a) <= 0.30f * characteristicScale ||
            std::abs(b) <= 0.30f * characteristicScale) {
            const glm::vec3 gOriginal = gradientOf(original, p, characteristicScale);
            const glm::vec3 gCompressed = gradientOf(reconstructed, p, characteristicScale);
            const float lo = glm::length(gOriginal);
            const float lc = glm::length(gCompressed);
            if (lo > 1.0e-3f && lc > 1.0e-3f) {
                const float c = std::clamp(glm::dot(gOriginal, gCompressed) / (lo * lc),
                                           -1.0f, 1.0f);
                const float degrees = std::acos(c) * 57.29577951308232f;
                maxNormalDeviation = std::max(maxNormalDeviation, degrees);
                haveNormal = true;
            }
        }
    }
    bounds.maxSdfError = maxError;
    bounds.rmsSdfError = count > 0
        ? static_cast<float>(std::sqrt(sumSq / static_cast<double>(count))) : 0.0f;
    bounds.normalizedError = maxError / characteristicScale;
    bounds.surfaceSensitiveError = surfaceError;
    bounds.surfaceDisplacement = maxDisplacement;
    bounds.normalDeviationDegrees = haveNormal ? maxNormalDeviation : 0.0f;
    bounds.lipschitzEstimate = std::max(estimateLipschitz(original, characteristicScale),
                                        estimateLipschitz(reconstructed, characteristicScale));
    bounds.lipschitzEstimate = std::max(bounds.lipschitzEstimate, 1.0f);
    if (!std::isfinite(bounds.lipschitzEstimate)) bounds.lipschitzEstimate = 1.0f;
    bounds.conservativeError = std::max(maxError, bounds.surfaceDisplacement);
    return bounds;
}

bool SdfErrorEvaluator::withinTolerance(const SdfErrorBounds& bounds,
                                        const SdfCompressionConfig& config) {
    return std::isfinite(bounds.maxSdfError) && bounds.maxSdfError >= 0.0f &&
           std::isfinite(bounds.rmsSdfError) && bounds.rmsSdfError >= 0.0f &&
           std::isfinite(bounds.surfaceDisplacement) &&
           bounds.surfaceDisplacement >= 0.0f &&
           std::isfinite(bounds.normalDeviationDegrees) &&
           bounds.normalDeviationDegrees >= 0.0f &&
           std::isfinite(bounds.lipschitzEstimate) &&
           bounds.lipschitzEstimate >= 1.0f &&
           std::isfinite(bounds.conservativeError) &&
           bounds.conservativeError >= bounds.maxSdfError - 1.0e-6f &&
           bounds.maxSdfError <= config.maxSdfError &&
           bounds.rmsSdfError <= config.rmsErrorThreshold &&
           bounds.surfaceDisplacement <= config.maxSurfaceDisplacement &&
           bounds.normalDeviationDegrees <= config.maxNormalDeviationDegrees;
}

float SdfErrorEvaluator::estimateLipschitz(const SdfVolume& volume,
                                           float characteristicScale) {
    if (!volume.valid()) return 1.0f;
    characteristicScale = std::max(characteristicScale, 1.0e-6f);
    const int n = volume.resolution();
    const float h = 1.0f / (n - 1);
    float maxGrad = 1.0f;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const int xm = std::max(0, x - 1), xp = std::min(n - 1, x + 1);
                const int ym = std::max(0, y - 1), yp = std::min(n - 1, y + 1);
                const int zm = std::max(0, z - 1), zp = std::min(n - 1, z + 1);
                const float v = volume.at(x, y, z);
                const float vx0 = volume.at(xm, y, z), vx1 = volume.at(xp, y, z);
                const float vy0 = volume.at(x, ym, z), vy1 = volume.at(x, yp, z);
                const float vz0 = volume.at(x, y, zm), vz1 = volume.at(x, y, zp);
                if (!std::isfinite(v) || !std::isfinite(vx0) || !std::isfinite(vx1) ||
                    !std::isfinite(vy0) || !std::isfinite(vy1) ||
                    !std::isfinite(vz0) || !std::isfinite(vz1)) continue;
                const float gx = (vx1 - vx0) / ((xp - xm) * h);
                const float gy = (vy1 - vy0) / ((yp - ym) * h);
                const float gz = (vz1 - vz0) / ((zp - zm) * h);
                maxGrad = std::max(maxGrad,
                                   std::sqrt(gx * gx + gy * gy + gz * gz) * characteristicScale);
            }
    return maxGrad;
}

float SdfErrorEvaluator::conservativeStep(float approximateDistance,
                                          float conservativeError,
                                          float lipschitzBound) {
    const float err = std::max(conservativeError, 0.0f);
    const float clearance = std::max(0.0f, std::abs(approximateDistance) - err);
    return clearance / std::max(lipschitzBound, 1.0e-4f);
}
