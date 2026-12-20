#include "src/geometry/octree/compression/SdfGpuRuntimeSelector.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/octree/compression/SdfRateDistortionOptimizer.hpp"

namespace {
struct DirectCostEstimate {
    float evalCost = 1.0f;
    float accessCost = 1.0f;
};

DirectCostEstimate estimateDirectCost(const SdfGeometryTemplate& tmpl) {
    DirectCostEstimate cost;
    switch (tmpl.kind) {
        case SdfRepresentationKind::Original:
            cost = {1.05f, 1.0f};
            break;
        case SdfRepresentationKind::Structural:
            cost = {1.0f, 1.0f};
            break;
        case SdfRepresentationKind::Symbol:
            cost = {1.10f, 1.0f};
            break;
        case SdfRepresentationKind::Fourier: {
            // Each DCT term evaluates three cosines per sample.
            const float terms = static_cast<float>(tmpl.fourier.frequencies.size());
            cost = {1.0f + 0.03f * terms, 1.0f + 0.01f * terms};
            break;
        }
        case SdfRepresentationKind::LowRank: {
            const float rank = static_cast<float>(std::max(1, tmpl.lowRank.rank));
            cost = {1.0f + 0.12f * rank, 1.8f};
            break;
        }
        case SdfRepresentationKind::Wavelet: {
            const float entries = static_cast<float>(tmpl.wavelet.positions.size());
            cost = {1.2f + 0.06f * entries, 1.8f};
            break;
        }
        case SdfRepresentationKind::Progressive: {
            const float layers = static_cast<float>(tmpl.progressive.residualLayers.size());
            cost = {2.2f + 0.05f * layers, 2.0f};
            break;
        }
        case SdfRepresentationKind::Lorenzo:
            // Direct decoding replays the whole lattice prefix per sample.
            cost = {4.0f, 2.8f};
            break;
        case SdfRepresentationKind::BlockFloat:
            cost = {1.25f, 1.2f};
            break;
        case SdfRepresentationKind::AdaptiveQuant:
            cost = {1.20f, 1.1f};
            break;
        default:
            cost = {SdfRateDistortionOptimizer::evaluationCost(tmpl.kind),
                    SdfRateDistortionOptimizer::memoryAccessCost(tmpl.kind)};
            break;
    }
    return cost;
}
} // namespace

SdfGpuRuntimeDecision SdfGpuRuntimeSelector::decide(
    const SdfGeometryTemplate& tmpl, const SdfCompressionConfig& rawConfig) {
    SdfCompressionConfig config = rawConfig;
    config.sanitize();
    SdfGpuRuntimeDecision decision;
    decision.predecodeResolution = static_cast<uint32_t>(
        std::clamp(config.predecodeResolution, 2, 16));
    const uint64_t denseBytes =
        static_cast<uint64_t>(decision.predecodeResolution) *
        decision.predecodeResolution * decision.predecodeResolution *
        sizeof(float) + 16u;
    decision.directBytes = tmpl.payloadBytes();
    decision.predecodedBytes = denseBytes;
    const DirectCostEstimate direct = estimateDirectCost(tmpl);
    decision.directEvalCost = direct.evalCost;
    decision.directMemoryAccessCost = direct.accessCost;
    decision.predecodedEvalCost = 1.15f;
    const float accessWeight = std::max(config.memoryAccessWeight, 0.0f);
    const float directScore = direct.evalCost + accessWeight * direct.accessCost;
    const float predecodedScore = decision.predecodedEvalCost + accessWeight * 1.0f;
    const bool structural = tmpl.kind == SdfRepresentationKind::Structural;
    const bool alreadyDense = tmpl.kind == SdfRepresentationKind::Symbol;
    switch (config.gpuRuntimeStrategy) {
        case SdfGpuRuntimeStrategy::DirectCompressed:
            decision.predecoded = false;
            break;
        case SdfGpuRuntimeStrategy::Predecoded:
            decision.predecoded = !structural;
            break;
        case SdfGpuRuntimeStrategy::Auto:
        default:
            // Switch only when direct evaluation is estimated to be
            // substantially more expensive (75% margin) than one dense
            // trilinear fetch; cheap native encodings keep their smaller
            // payloads.
            decision.predecoded = !structural && !alreadyDense &&
                directScore > predecodedScore * 1.75f;
            break;
    }
    return decision;
}
