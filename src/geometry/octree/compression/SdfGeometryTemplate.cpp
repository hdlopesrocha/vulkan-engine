#include "src/geometry/octree/compression/SdfGeometryTemplate.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/sdf/core/SDF.hpp"

#include "src/geometry/octree/compression/SdfAdaptiveQuantizedCompressor.hpp"
#include "src/geometry/octree/compression/SdfBlockFloatingPointCompressor.hpp"
#include "src/geometry/octree/compression/SdfFourierCompressor.hpp"
#include "src/geometry/octree/compression/SdfLorenzoCompressor.hpp"
#include "src/geometry/octree/compression/SdfLowRankCompressor.hpp"
#include "src/geometry/octree/compression/SdfProgressiveCompressor.hpp"
#include "src/geometry/octree/compression/SdfWaveletCompressor.hpp"

namespace {
float evaluateOriginalTree(const SdfSourceTree& tree, const glm::vec3& local) {
    if (tree.empty()) return INFINITY;
    const BoundingCube cube(glm::vec3(0.0f), 1.0f);
    return tree.evaluate(cube.getMin() + local * cube.getLengthX());
}
} // namespace

bool SdfGeometryTemplate::valid() const {
    if (localMax.x <= localMin.x || localMax.y <= localMin.y ||
        localMax.z <= localMin.z) return false;
    switch (kind) {
        case SdfRepresentationKind::Structural: return structural.valid;
        case SdfRepresentationKind::Symbol: return canonicalVolume.valid();
        case SdfRepresentationKind::Fourier: return fourier.valid();
        case SdfRepresentationKind::Wavelet: return wavelet.valid();
        case SdfRepresentationKind::LowRank: return lowRank.valid();
        case SdfRepresentationKind::Progressive: return progressive.valid();
        case SdfRepresentationKind::Lorenzo: return lorenzo.valid();
        case SdfRepresentationKind::BlockFloat: return blockFloat.valid();
        case SdfRepresentationKind::AdaptiveQuant: return adaptiveQuant.valid();
        case SdfRepresentationKind::Original:
            return !originalSource.empty() || canonicalVolume.valid();
        default: return false;
    }
}

uint64_t SdfGeometryTemplate::payloadBytes() const {
    uint64_t result = 64u + lods.size() * sizeof(SdfTemplateLod);
    switch (kind) {
        case SdfRepresentationKind::Structural:
            result += sizeof(SdfStructuralNode);
            break;
        case SdfRepresentationKind::Symbol:
            result += canonicalVolume.memoryBytes();
            break;
        case SdfRepresentationKind::Fourier:
            result += fourier.memoryBytes();
            break;
        case SdfRepresentationKind::Wavelet:
            result += wavelet.memoryBytes();
            break;
        case SdfRepresentationKind::LowRank:
            result += lowRank.memoryBytes();
            break;
        case SdfRepresentationKind::Progressive:
            result += progressive.memoryBytes();
            break;
        case SdfRepresentationKind::Lorenzo:
            result += lorenzo.memoryBytes();
            break;
        case SdfRepresentationKind::BlockFloat:
            result += blockFloat.memoryBytes();
            break;
        case SdfRepresentationKind::AdaptiveQuant:
            result += adaptiveQuant.memoryBytes();
            break;
        case SdfRepresentationKind::Original:
            result += originalSource.nodes.size() * sizeof(SdfSourceNode);
            break;
        default:
            break;
    }
    return result;
}

uint64_t SdfGeometryTemplate::memoryBytes() const {
    return payloadBytes() > encodedBytes ? payloadBytes() : encodedBytes;
}

float SdfGeometryTemplate::evaluateLocal(const glm::vec3& local, int lodLevel) const {
    const glm::vec3 bounds = localMax - localMin;
    if (bounds.x <= 0.0f || bounds.y <= 0.0f || bounds.z <= 0.0f) return INFINITY;
    const glm::vec3 u = (local - localMin) / bounds;
    switch (kind) {
        case SdfRepresentationKind::Structural: {
            if (!structural.valid) return INFINITY;
            float sdf[8];
            for (int i = 0; i < 8; ++i) sdf[i] = structural.sdf[i];
            const BoundingCube cube(glm::vec3(0.0f), 1.0f);
            return SDF::interpolate(sdf, glm::clamp(u, glm::vec3(0.0f), glm::vec3(1.0f)), cube);
        }
        case SdfRepresentationKind::Symbol:
            return canonicalVolume.valid() ? canonicalVolume.sample(u) : INFINITY;
        case SdfRepresentationKind::Fourier:
            return SdfFourierCompressor::evaluate(fourier, u);
        case SdfRepresentationKind::Wavelet:
            return SdfWaveletCompressor::evaluate(
                wavelet, u, lodLevel < 0 ? wavelet.levels : lodLevel);
        case SdfRepresentationKind::LowRank:
            return SdfLowRankCompressor::evaluate(lowRank, u);
        case SdfRepresentationKind::Progressive: {
            const int level = lodLevel < 0 ? progressive.levels
                : std::clamp(lodLevel, 0, progressive.levels);
            return SdfProgressiveCompressor::evaluate(progressive, u, level);
        }
        case SdfRepresentationKind::Lorenzo:
            return SdfLorenzoCompressor::evaluate(lorenzo, u);
        case SdfRepresentationKind::BlockFloat:
            return SdfBlockFloatingPointCompressor::evaluate(blockFloat, u);
        case SdfRepresentationKind::AdaptiveQuant:
            return SdfAdaptiveQuantizedCompressor::evaluate(adaptiveQuant, u);
        case SdfRepresentationKind::Original:
            if (!originalSource.empty())
                return evaluateOriginalTree(originalSource, u);
            return canonicalVolume.valid() ? canonicalVolume.sample(u) : INFINITY;
        default:
            return INFINITY;
    }
}

SdfVolume SdfGeometryTemplate::reconstructVolume(int resolution, int lodLevel) const {
    const int n = std::max(2, resolution);
    switch (kind) {
        case SdfRepresentationKind::Symbol:
            if (canonicalVolume.valid()) {
                SdfVolume out(n);
                out.resampleFrom(canonicalVolume);
                return out;
            }
            break;
        case SdfRepresentationKind::Fourier:
            if (fourier.valid()) return SdfFourierCompressor::reconstruct(fourier);
            break;
        case SdfRepresentationKind::Wavelet:
            if (wavelet.valid())
                return SdfWaveletCompressor::reconstruct(
                    wavelet, lodLevel < 0 ? wavelet.levels : lodLevel);
            break;
        case SdfRepresentationKind::LowRank:
            if (lowRank.valid()) return SdfLowRankCompressor::reconstruct(lowRank);
            break;
        case SdfRepresentationKind::Progressive:
            if (progressive.valid())
                return SdfProgressiveCompressor::reconstruct(
                    progressive, lodLevel < 0 ? progressive.levels
                                              : std::clamp(lodLevel, 0, progressive.levels));
            break;
        case SdfRepresentationKind::Lorenzo:
            if (lorenzo.valid()) return SdfLorenzoCompressor::reconstruct(lorenzo);
            break;
        case SdfRepresentationKind::BlockFloat:
            if (blockFloat.valid())
                return SdfBlockFloatingPointCompressor::reconstruct(blockFloat);
            break;
        case SdfRepresentationKind::AdaptiveQuant:
            if (adaptiveQuant.valid())
                return SdfAdaptiveQuantizedCompressor::reconstruct(adaptiveQuant);
            break;
        default:
            break;
    }
    SdfVolume out(n);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const glm::vec3 local(static_cast<float>(x) / (n - 1),
                                      static_cast<float>(y) / (n - 1),
                                      static_cast<float>(z) / (n - 1));
                out.at(x, y, z) = evaluateLocal(local, lodLevel);
            }
    return out;
}
