#include "src/geometry/octree/compression/SdfRateDistortionOptimizer.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/octree/compression/SdfErrorEvaluator.hpp"
#include "src/geometry/octree/compression/SdfFourierCompressor.hpp"
#include "src/geometry/octree/compression/SdfGeometryDescriptor.hpp"
#include "src/geometry/octree/compression/SdfSpatialInstance.hpp"

float SdfRateDistortionOptimizer::regionAnalysisComplexity(
    const SdfVolume& volume, const SdfCompressionConfig& config) {
    if (!volume.valid()) return 0.0f;
    const SdfGeometryDescriptor desc = SdfGeometryDescriptor::compute(volume);
    const float fourierSuitability = SdfFourierCompressor::suitability(volume);
    const float variation = std::clamp(desc.gradientVariance * 0.25f +
                                       desc.curvatureEstimate * 0.05f, 0.0f, 2.0f);
    const float surfaceWeight = std::clamp((desc.surfaceArea + desc.zeroLevelFraction) * 2.0f,
                                           0.0f, 1.0f);
    const float complexity = (1.0f - fourierSuitability) * 0.6f +
                             variation * 0.25f + surfaceWeight * 0.15f;
    (void)config;
    return std::clamp(complexity, 0.0f, 1.0f);
}

bool SdfRateDistortionOptimizer::withinErrorLimits(
    const SdfErrorBounds& bounds, const SdfCompressionConfig& config) {
    return SdfErrorEvaluator::withinTolerance(bounds, config);
}

float SdfRateDistortionOptimizer::normalizedDistortion(
    const SdfErrorBounds& bounds, const SdfCompressionConfig& config) {
    const float maxTerm = bounds.maxSdfError / std::max(config.maxSdfError, 1.0e-6f);
    const float rmsTerm = bounds.rmsSdfError / std::max(config.rmsErrorThreshold, 1.0e-6f);
    const float surfaceTerm = bounds.surfaceDisplacement /
                              std::max(config.maxSurfaceDisplacement, 1.0e-6f);
    const float normalTerm = bounds.normalDeviationDegrees /
                             std::max(config.maxNormalDeviationDegrees, 1.0e-6f);
    return 0.25f * (maxTerm + rmsTerm + surfaceTerm + normalTerm);
}

float SdfRateDistortionOptimizer::evaluationCost(SdfRepresentationKind kind) {
    switch (kind) {
        case SdfRepresentationKind::Original: return 1.0f;
        case SdfRepresentationKind::Structural: return 1.0f;
        case SdfRepresentationKind::Symbol: return 1.1f;
        case SdfRepresentationKind::Wavelet: return 1.55f;
        case SdfRepresentationKind::Fourier: return 2.0f;
        case SdfRepresentationKind::LowRank: return 2.4f;
        case SdfRepresentationKind::Progressive: return 2.2f;
        case SdfRepresentationKind::Lorenzo: return 2.6f;
        case SdfRepresentationKind::BlockFloat: return 1.25f;
        case SdfRepresentationKind::AdaptiveQuant: return 1.3f;
        default: return 2.0f;
    }
}

float SdfRateDistortionOptimizer::memoryAccessCost(SdfRepresentationKind kind) {
    switch (kind) {
        case SdfRepresentationKind::Original: return 1.0f;
        case SdfRepresentationKind::Structural: return 1.0f;
        case SdfRepresentationKind::Symbol: return 1.0f;
        case SdfRepresentationKind::Wavelet: return 1.7f;
        case SdfRepresentationKind::Fourier: return 2.2f;
        case SdfRepresentationKind::LowRank: return 2.0f;
        case SdfRepresentationKind::Progressive: return 2.0f;
        case SdfRepresentationKind::Lorenzo: return 2.8f;
        case SdfRepresentationKind::BlockFloat: return 1.2f;
        case SdfRepresentationKind::AdaptiveQuant: return 1.1f;
        default: return 1.5f;
    }
}

float SdfRateDistortionOptimizer::score(const SdfCompressionCandidate& candidate,
                                        const SdfCompressionConfig& config,
                                        uint64_t originalBytes) {
    if (!candidate.valid) return 1.0e30f;
    const float R = static_cast<float>(candidate.totalBytes) /
                    static_cast<float>(std::max<uint64_t>(1u, originalBytes));
    const float D = normalizedDistortion(candidate.errorBounds, config);
    const float access = candidate.memoryAccessCost > 0.0f
        ? candidate.memoryAccessCost : 1.0f;
    const float C = (candidate.gpuEvalCost +
                     config.memoryAccessWeight * access) /
                    std::max(config.gpuCostNormalization, 1.0e-4f);
    return R + config.qualityWeightLambda * D +
           config.performanceWeightMu * C;
}

int SdfRateDistortionOptimizer::select(
    const std::vector<SdfCompressionCandidate>& candidates,
    const SdfCompressionConfig& config, uint64_t originalBytes,
    bool allowNoSavings, bool* outRejectedForSavings) {
    int bestIndex = -1;
    float bestScore = 1.0e30f;
    bool rejectedForSavings = false;
    const uint64_t maxBytes = config.minSavingsRatio > 0.0f
        ? static_cast<uint64_t>(static_cast<double>(originalBytes) /
                                static_cast<double>(config.minSavingsRatio))
        : originalBytes;
    for (size_t i = 0; i < candidates.size(); ++i) {
        const SdfCompressionCandidate& c = candidates[i];
        if (!c.valid) continue;
        if (!withinErrorLimits(c.errorBounds, config)) continue;
        if (!allowNoSavings && c.totalBytes > maxBytes) {
            rejectedForSavings = true;
            continue;
        }
        const float value = score(c, config, originalBytes);
        if (value < bestScore) {
            bestScore = value;
            bestIndex = static_cast<int>(i);
        }
    }
    if (outRejectedForSavings)
        *outRejectedForSavings = bestIndex < 0 && rejectedForSavings;
    return bestIndex;
}
