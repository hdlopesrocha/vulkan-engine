#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "src/geometry/octree/compression/SdfAdaptiveQuantizedCompressor.hpp"
#include "src/geometry/octree/compression/SdfBlockFloatingPointCompressor.hpp"
#include "src/geometry/octree/compression/SdfCompressionCandidate.hpp"
#include "src/geometry/octree/compression/SdfLorenzoCompressor.hpp"
#include "src/geometry/octree/compression/SdfErrorEvaluator.hpp"
#include "src/geometry/octree/compression/SdfFourierCompressor.hpp"
#include "src/geometry/octree/compression/SdfGeometryDescriptor.hpp"
#include "src/geometry/octree/compression/SdfGpuRuntimeSelector.hpp"
#include "src/geometry/octree/compression/SdfLowRankCompressor.hpp"
#include "src/geometry/octree/compression/SdfProgressiveCompressor.hpp"
#include "src/geometry/octree/compression/SdfRateDistortionOptimizer.hpp"
#include "src/geometry/octree/compression/SdfRecursiveCompressor.hpp"
#include "src/geometry/octree/compression/SdfSymbolDictionary.hpp"
#include "src/geometry/octree/compression/SdfWaveletCompressor.hpp"
#include "src/geometry/sdf/core/SDF.hpp"

namespace {

class ElapsedMs {
public:
    ElapsedMs() : start_(std::chrono::steady_clock::now()) {}
    double mark() {
        const auto now = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(now - start_).count();
        start_ = now;
        return ms;
    }
private:
    std::chrono::steady_clock::time_point start_;
};

struct RegionSpec {
    int32_t nodeIndex = -1;
    BoundingCube cube;
    SdfSourceNode sourceNode;
    bool synthetic = false;
};

struct PendingCandidate {
    SdfCompressionCandidate candidate;
    SdfGeometryTemplate tmpl;
    bool hasNewTemplate = false;
    bool reuseSymbol = false;
    uint32_t symbolId = 0;
};

uint8_t geometryTypeBits(SpaceType type) {
    if (type == SpaceType::Solid) return 1u;
    if (type == SpaceType::Empty) return 2u;
    return 0u;
}

SdfSourceTree buildLocalSourceTree(const SdfSourceTree& source,
                                   const RegionSpec& region, float cubeLength) {
    SdfSourceTree local;
    local.rootCube = BoundingCube(glm::vec3(0.0f), 1.0f);
    local.rootIndex = 0;
    if (region.synthetic || !source.containsNode(region.nodeIndex)) {
        SdfSourceNode node = region.sourceNode;
        for (float& v : node.sdf)
            if (std::isfinite(v)) v /= cubeLength;
        for (int i = 0; i < 8; ++i) node.children[i] = -1;
        local.nodes.push_back(node);
        local.refreshCubes();
        return local;
    }
    std::map<int32_t, int32_t> remap;
    std::function<int32_t(int32_t)> copyNode = [&](int32_t oldIndex) -> int32_t {
        if (!source.containsNode(oldIndex)) return -1;
        const auto existing = remap.find(oldIndex);
        if (existing != remap.end()) return existing->second;
        const int32_t newIndex = static_cast<int32_t>(local.nodes.size());
        remap[oldIndex] = newIndex;
        SdfSourceNode node = source.nodes[static_cast<size_t>(oldIndex)];
        for (float& v : node.sdf)
            if (std::isfinite(v)) v /= cubeLength;
        for (int i = 0; i < 8; ++i) node.children[i] = -1;
        local.nodes.push_back(node);
        const SdfSourceNode& srcNode = source.nodes[static_cast<size_t>(oldIndex)];
        for (int slot = 0; slot < 8; ++slot) {
            const int32_t child = srcNode.children[slot];
            if (child >= 0)
                local.nodes[static_cast<size_t>(newIndex)].children[slot] = copyNode(child);
        }
        return newIndex;
    };
    local.rootIndex = copyNode(region.nodeIndex);
    local.refreshCubes();
    return local;
}

SdfGeometryTemplate makeSingleLodTemplate(SdfGeometryTemplate tmpl,
                                          const SdfGeometryDescriptor& desc,
                                          uint32_t methodId, float gpuCost,
                                          const SdfErrorBounds& bounds) {
    tmpl.descriptor = desc;
    tmpl.geometrySignature = desc.signature;
    tmpl.structuralHash = desc.signature;
    tmpl.methodId = methodId;
    tmpl.gpuEvalCost = gpuCost;
    tmpl.errorBounds = bounds;
    SdfTemplateLod lod;
    lod.level = 0;
    lod.kind = tmpl.kind;
    lod.maxSdfError = bounds.maxSdfError;
    lod.rmsSdfError = bounds.rmsSdfError;
    lod.surfaceErrorEstimate = bounds.surfaceDisplacement;
    lod.normalDeviationDegrees = bounds.normalDeviationDegrees;
    lod.gpuEvalCost = gpuCost;
    tmpl.lods.clear();
    tmpl.lods.push_back(lod);
    tmpl.encodedBytes = tmpl.payloadBytes();
    tmpl.lods[0].memoryBytes = tmpl.encodedBytes;
    return tmpl;
}

void finalizeStats(SdfCompressedOctree& doc, const SdfSourceTree& source,
                   const SdfCompressionConfig& config, double compressionMs,
                   const SdfCompressionStats& timing) {
    doc.config = config;
    SdfCompressionStats stats = timing;
    stats.sourceNodes = source.nodes.size();
    stats.surfaceSourceNodes = source.surfaceNodeCount();
    stats.originalBytes = source.nodes.size() * sizeof(SdfSourceNode);
    stats.uniqueTemplates = doc.templates.size();
    stats.compressedNodes = doc.templates.size();
    stats.compressedInstances = doc.instances.size();
    stats.templateBytes = 0u;
    stats.coefficientBytes = 0u;
    stats.residualBytes = 0u;
    stats.structuralRegions = 0u;
    stats.symbolRegions = 0u;
    stats.fourierRegions = 0u;
    stats.waveletRegions = 0u;
    stats.lowRankRegions = 0u;
    stats.progressiveRegions = 0u;
    stats.lorenzoRegions = 0u;
    stats.blockFloatRegions = 0u;
    stats.adaptiveQuantRegions = 0u;
    stats.originalFallbackRegions = 0u;
    stats.runtimeDirectTemplates = 0u;
    stats.runtimePredecodedTemplates = 0u;
    stats.symbolCount = 0u;
    uint64_t symbolInstances = 0u;
    for (SdfGeometryTemplate& t : doc.templates) {
        t.encodedBytes = t.payloadBytes();
        stats.templateBytes += t.encodedBytes;
        stats.coefficientBytes += t.fourier.memoryBytes() + t.wavelet.memoryBytes() +
                                  t.lowRank.memoryBytes();
        stats.residualBytes += t.progressive.memoryBytes();
        const SdfGpuRuntimeDecision runtime =
            SdfGpuRuntimeSelector::decide(t, config);
        if (runtime.predecoded) ++stats.runtimePredecodedTemplates;
        else ++stats.runtimeDirectTemplates;
        switch (t.kind) {
            case SdfRepresentationKind::Structural: ++stats.structuralRegions; break;
            case SdfRepresentationKind::Symbol: ++stats.symbolRegions; ++stats.symbolCount; break;
            case SdfRepresentationKind::Fourier: ++stats.fourierRegions; break;
            case SdfRepresentationKind::Wavelet: ++stats.waveletRegions; break;
            case SdfRepresentationKind::LowRank: ++stats.lowRankRegions; break;
            case SdfRepresentationKind::Progressive: ++stats.progressiveRegions; break;
            case SdfRepresentationKind::Lorenzo: ++stats.lorenzoRegions; break;
            case SdfRepresentationKind::BlockFloat: ++stats.blockFloatRegions; break;
            case SdfRepresentationKind::AdaptiveQuant: ++stats.adaptiveQuantRegions; break;
            case SdfRepresentationKind::Original: ++stats.originalFallbackRegions; break;
            default: break;
        }
    }
    stats.instanceBytes = doc.instances.size() * sizeof(SdfSpatialInstance);
    stats.compressedBytes = stats.templateBytes + stats.instanceBytes;
    stats.compressionRatio = stats.compressedBytes > 0u
        ? static_cast<double>(stats.originalBytes) /
          static_cast<double>(stats.compressedBytes) : 1.0;
    stats.maxSdfError = 0.0f;
    stats.rmsSdfError = 0.0f;
    stats.maxSurfaceDisplacement = 0.0f;
    stats.maxNormalDeviationDegrees = 0.0f;
    double rmsSqSum = 0.0;
    uint64_t rmsCount = 0u;
    double costSum = 0.0;
    for (const SdfSpatialInstance& inst : doc.instances) {
        stats.maxSdfError = std::max(stats.maxSdfError, inst.errorBounds.maxSdfError);
        stats.rmsSdfError = std::max(stats.rmsSdfError, inst.errorBounds.rmsSdfError);
        rmsSqSum += static_cast<double>(inst.errorBounds.rmsSdfError) *
                    inst.errorBounds.rmsSdfError;
        ++rmsCount;
        stats.maxSurfaceDisplacement = std::max(stats.maxSurfaceDisplacement,
                                                inst.errorBounds.surfaceDisplacement);
        stats.maxNormalDeviationDegrees = std::max(
            stats.maxNormalDeviationDegrees, inst.errorBounds.normalDeviationDegrees);
        const SdfGeometryTemplate* tmpl = doc.templateById(inst.templateId);
        if (tmpl) {
            costSum += tmpl->gpuEvalCost;
            if (tmpl->kind == SdfRepresentationKind::Symbol) ++symbolInstances;
        }
    }
    if (rmsCount > 0u)
        stats.rmsSdfError = static_cast<float>(std::sqrt(rmsSqSum / static_cast<double>(rmsCount)));
    stats.symbolReuseCount = symbolInstances > stats.symbolCount
        ? symbolInstances - stats.symbolCount : 0u;
    stats.gpuEvalCostEstimate = !doc.instances.empty()
        ? static_cast<float>(costSum / static_cast<double>(doc.instances.size())) : 1.0f;
    stats.compressionTimeMs = compressionMs;
    doc.stats = stats;
}

} // namespace

SdfCompressionStats SdfCompressionEngine::summarize(const SdfCompressedOctree& document) {
    SdfCompressedOctree copy = document;
    SdfSourceTree empty;
    copy.stats.originalBytes = document.stats.originalBytes;
    copy.stats.sourceNodes = document.stats.sourceNodes;
    copy.stats.surfaceSourceNodes = document.stats.surfaceSourceNodes;
    // Recompute payload totals without requiring the original tree.
    copy.stats.templateBytes = 0u;
    copy.stats.coefficientBytes = 0u;
    copy.stats.residualBytes = 0u;
    copy.stats.structuralRegions = 0u;
    copy.stats.symbolRegions = 0u;
    copy.stats.fourierRegions = 0u;
    copy.stats.waveletRegions = 0u;
    copy.stats.lowRankRegions = 0u;
    copy.stats.progressiveRegions = 0u;
    copy.stats.lorenzoRegions = 0u;
    copy.stats.blockFloatRegions = 0u;
    copy.stats.adaptiveQuantRegions = 0u;
    copy.stats.originalFallbackRegions = 0u;
    copy.stats.runtimeDirectTemplates = 0u;
    copy.stats.runtimePredecodedTemplates = 0u;
    copy.stats.symbolCount = 0u;
    for (const SdfGeometryTemplate& t : copy.templates) {
        copy.stats.templateBytes += t.payloadBytes();
        copy.stats.coefficientBytes += t.fourier.memoryBytes() + t.wavelet.memoryBytes() +
                                       t.lowRank.memoryBytes();
        copy.stats.residualBytes += t.progressive.memoryBytes();
        const SdfGpuRuntimeDecision runtime =
            SdfGpuRuntimeSelector::decide(t, copy.config);
        if (runtime.predecoded) ++copy.stats.runtimePredecodedTemplates;
        else ++copy.stats.runtimeDirectTemplates;
        switch (t.kind) {
            case SdfRepresentationKind::Structural: ++copy.stats.structuralRegions; break;
            case SdfRepresentationKind::Symbol: ++copy.stats.symbolRegions; ++copy.stats.symbolCount; break;
            case SdfRepresentationKind::Fourier: ++copy.stats.fourierRegions; break;
            case SdfRepresentationKind::Wavelet: ++copy.stats.waveletRegions; break;
            case SdfRepresentationKind::LowRank: ++copy.stats.lowRankRegions; break;
            case SdfRepresentationKind::Progressive: ++copy.stats.progressiveRegions; break;
            case SdfRepresentationKind::Lorenzo: ++copy.stats.lorenzoRegions; break;
            case SdfRepresentationKind::BlockFloat: ++copy.stats.blockFloatRegions; break;
            case SdfRepresentationKind::AdaptiveQuant: ++copy.stats.adaptiveQuantRegions; break;
            case SdfRepresentationKind::Original: ++copy.stats.originalFallbackRegions; break;
            default: break;
        }
    }
    copy.stats.instanceBytes = copy.instances.size() * sizeof(SdfSpatialInstance);
    copy.stats.compressedBytes = copy.stats.templateBytes + copy.stats.instanceBytes;
    copy.stats.compressionRatio = copy.stats.compressedBytes > 0u
        ? static_cast<double>(copy.stats.originalBytes) /
          static_cast<double>(copy.stats.compressedBytes) : 1.0;
    (void)empty;
    return copy.stats;
}

SdfCompressedOctree SdfCompressionEngine::compress(const Octree& tree,
                                                   const SdfCompressionConfig& config) {
    const SdfSourceTree source = SdfSourceTree::fromOctree(tree);
    return compress(source, config);
}

SdfCompressedOctree SdfCompressionEngine::compress(const SdfSourceTree& source,
                                                   const SdfCompressionConfig& rawConfig) {
    const auto totalStart = std::chrono::steady_clock::now();
    SdfCompressionConfig config = rawConfig;
    config.sanitize();
    SdfCompressionStats timing;
    if (source.nodes.empty()) {
        SdfCompressedOctree empty;
        empty.config = config;
        finalizeStats(empty, source, config, 0.0, timing);
        return empty;
    }
    if (config.algorithm == SdfCompressionAlgorithm::Recursive) {
        ElapsedMs hashTimer;
        SdfCompressedOctree doc = SdfRecursiveCompressor::encode(source, config);
        timing.hashingTimeMs = hashTimer.mark();
        const double totalMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - totalStart).count();
        finalizeStats(doc, source, config, totalMs, timing);
        return doc;
    }

    SdfCompressedOctree doc;
    doc.config = config;
    SdfSymbolDictionary dictionary;
    std::map<uint32_t, SdfGeometryTemplate> symbolTemplates;
    std::map<uint32_t, uint32_t> symbolOutputTemplate;
    const SdfCompressionAlgorithm mode = config.algorithm;
    const bool explicitMode = mode != SdfCompressionAlgorithm::Hybrid;
    const bool allowNoSavings = explicitMode && config.allowExplicitMethodNoSavings;
    const int n = std::clamp(config.samplingDensity, 4, 32);
    const uint64_t instanceBytes = sizeof(SdfSpatialInstance);

    ElapsedMs totalTimer;
    std::function<void(const RegionSpec&, int)> processRegion =
        [&](const RegionSpec& region, int depth) {
            const float cubeLength = std::max(region.cube.getLengthX(), 1.0e-6f);
            const uint64_t originalRegionBytes = region.synthetic ? 0u
                : source.subtreeBytes(region.nodeIndex);
            SdfVolume sourceVolume = source.extractVolumeInCube(region.cube, n);
            bool allFinite = sourceVolume.valid();
            for (float& v : sourceVolume.samples()) {
                if (std::isfinite(v)) v /= cubeLength;
                else allFinite = false;
            }
            if (!allFinite) {
                // Near sentinel corners: only exact subtree fallback is safe.
                if (!region.synthetic && source.containsNode(region.nodeIndex) &&
                    depth < config.maxCompressionDepth) {
                    const SdfSourceNode& node = source.nodes[static_cast<size_t>(region.nodeIndex)];
                    bool hasChild = false;
                    for (int slot = 0; slot < 8; ++slot) {
                        if (node.children[slot] >= 0) { hasChild = true; break; }
                    }
                    if (hasChild) {
                        for (int slot = 0; slot < 8; ++slot) {
                            RegionSpec childSpec;
                            childSpec.cube = region.cube.getChild(slot);
                            const int32_t childIndex = node.children[slot];
                            childSpec.nodeIndex = childIndex;
                            if (childIndex >= 0 && source.containsNode(childIndex)) {
                                childSpec.sourceNode = source.nodes[static_cast<size_t>(childIndex)];
                                childSpec.synthetic = false;
                            } else {
                                SdfSourceNode syntheticNode = node;
                                for (int i = 0; i < 8; ++i) syntheticNode.children[i] = -1;
                                SDF::getChildSDF(node.sdf, static_cast<unsigned>(slot),
                                                 syntheticNode.sdf);
                                syntheticNode.bits = geometryTypeBits(SDF::eval(syntheticNode.sdf));
                                childSpec.sourceNode = syntheticNode;
                                childSpec.synthetic = true;
                            }
                            processRegion(childSpec, depth + 1);
                        }
                        return;
                    }
                }
                SdfGeometryTemplate tmpl;
                tmpl.kind = SdfRepresentationKind::Original;
                tmpl.originalSource = buildLocalSourceTree(source, region, cubeLength);
                SdfErrorBounds zero;
                SdfGeometryDescriptor desc = SdfGeometryDescriptor::compute(sourceVolume);
                tmpl = makeSingleLodTemplate(std::move(tmpl), desc, 0u, 1.0f, zero);
                const uint32_t tid = doc.addTemplate(std::move(tmpl));
                SdfSpatialInstance inst;
                inst.templateId = tid;
                inst.position = region.cube.getMin();
                inst.scale = glm::vec3(cubeLength);
                inst.brushIndex = region.sourceNode.brushIndex;
                inst.textureType = region.sourceNode.textureType;
                inst.data = region.sourceNode.data;
                inst.hsv = region.sourceNode.hsv;
                inst.hasMaterialOverride = true;
                inst.sourceNode = static_cast<uint32_t>(std::max<int32_t>(0, region.nodeIndex));
                doc.addInstance(inst);
                return;
            }

            const SdfGeometryDescriptor desc = SdfGeometryDescriptor::compute(sourceVolume);
            std::vector<PendingCandidate> pending;
            auto addPending = [&](PendingCandidate pc) {
                pc.candidate.memoryAccessCost =
                    SdfRateDistortionOptimizer::memoryAccessCost(pc.candidate.kind);
                pending.push_back(std::move(pc));
            };
            auto evaluateCandidate = [&](const SdfVolume& reconstructed) {
                return SdfErrorEvaluator::evaluate(sourceVolume, reconstructed,
                                                   config, 1.0f);
            };
            auto populated = [&](const SdfErrorBounds& bounds) {
                return SdfErrorEvaluator::withinTolerance(bounds, config);
            };

            // Symbol Dictionary candidate.
            if (!explicitMode || mode == SdfCompressionAlgorithm::Symbol) {
                ElapsedMs timer;
                float symMax = 0.0f, symRms = 0.0f;
                int found = dictionary.findBest(sourceVolume, config.symbolTolerance,
                                                &symMax, &symRms);
                SdfGeometryTemplate symbolTmpl;
                bool hasNew = false;
                uint32_t symbolId = 0;
                if (found >= 0) {
                    symbolId = static_cast<uint32_t>(found);
                    const auto it = symbolTemplates.find(symbolId);
                    if (it != symbolTemplates.end()) {
                        const SdfErrorBounds err = evaluateCandidate(it->second.canonicalVolume);
                        if (populated(err)) {
                            PendingCandidate pc;
                            pc.candidate.kind = SdfRepresentationKind::Symbol;
                            pc.candidate.valid = true;
                            pc.candidate.requiresNewTemplate =
                                symbolOutputTemplate.find(symbolId) == symbolOutputTemplate.end();
                            pc.candidate.existingTemplateId = pc.candidate.requiresNewTemplate
                                ? 0u : symbolOutputTemplate[symbolId];
                            const uint64_t tmplBytes = pc.candidate.requiresNewTemplate
                                ? it->second.payloadBytes() : 0u;
                            pc.candidate.templateBytes = tmplBytes;
                            pc.candidate.instanceBytes = instanceBytes;
                            pc.candidate.totalBytes = tmplBytes + instanceBytes;
                            pc.candidate.coefficientBytes = it->second.canonicalVolume.memoryBytes();
                            pc.candidate.gpuEvalCost = SdfRateDistortionOptimizer::evaluationCost(
                                SdfRepresentationKind::Symbol);
                            pc.candidate.errorBounds = err;
                            pc.candidate.cpuCostMs = timer.mark();
                            pc.hasNewTemplate = pc.candidate.requiresNewTemplate;
                            if (pc.hasNewTemplate) pc.tmpl = it->second;
                            pc.reuseSymbol = true;
                            pc.symbolId = symbolId;
                            addPending(std::move(pc));
                        }
                    }
                } else {
                    symbolId = dictionary.addSymbol(sourceVolume);
                    symbolTmpl.kind = SdfRepresentationKind::Symbol;
                    symbolTmpl.canonicalVolume = sourceVolume;
                    SdfErrorBounds zero;
                    symbolTmpl = makeSingleLodTemplate(std::move(symbolTmpl), desc,
                                                       static_cast<uint32_t>(SdfCompressionAlgorithm::Symbol),
                                                       1.1f, zero);
                    symbolTemplates[symbolId] = symbolTmpl;
                    PendingCandidate pc;
                    pc.candidate.kind = SdfRepresentationKind::Symbol;
                    pc.candidate.valid = symbolTmpl.valid();
                    pc.candidate.requiresNewTemplate = true;
                    pc.candidate.templateBytes = symbolTmpl.payloadBytes();
                    pc.candidate.instanceBytes = instanceBytes;
                    pc.candidate.totalBytes = pc.candidate.templateBytes + instanceBytes;
                    pc.candidate.coefficientBytes = sourceVolume.memoryBytes();
                    pc.candidate.gpuEvalCost = 1.1f;
                    pc.candidate.errorBounds = zero;
                    pc.candidate.cpuCostMs = timer.mark();
                    pc.hasNewTemplate = true;
                    pc.tmpl = symbolTmpl;
                    pc.symbolId = symbolId;
                    addPending(std::move(pc));
                    hasNew = true;
                }
                timing.symbolTimeMs += timer.mark();
                (void)hasNew;
            }

            // Fourier candidate.
            if (!explicitMode || mode == SdfCompressionAlgorithm::Fourier) {
                ElapsedMs timer;
                SdfGeometryTemplate tmpl;
                tmpl.kind = SdfRepresentationKind::Fourier;
                tmpl.fourier = SdfFourierCompressor::encode(sourceVolume, config);
                if (tmpl.fourier.valid()) {
                    const SdfVolume recon = SdfFourierCompressor::reconstruct(tmpl.fourier);
                    const SdfErrorBounds err = evaluateCandidate(recon);
                    tmpl = makeSingleLodTemplate(std::move(tmpl), desc,
                                                 static_cast<uint32_t>(SdfCompressionAlgorithm::Fourier),
                                                 SdfRateDistortionOptimizer::evaluationCost(
                                                     SdfRepresentationKind::Fourier),
                                                 err);
                    PendingCandidate pc;
                    pc.candidate.kind = SdfRepresentationKind::Fourier;
                    pc.candidate.valid = true;
                    pc.candidate.templateBytes = tmpl.payloadBytes();
                    pc.candidate.instanceBytes = instanceBytes;
                    pc.candidate.totalBytes = pc.candidate.templateBytes + instanceBytes;
                    pc.candidate.coefficientBytes = tmpl.fourier.memoryBytes();
                    pc.candidate.gpuEvalCost = tmpl.gpuEvalCost;
                    pc.candidate.errorBounds = err;
                    pc.candidate.cpuCostMs = timer.mark();
                    pc.hasNewTemplate = true;
                    pc.tmpl = std::move(tmpl);
                    addPending(std::move(pc));
                }
                timing.fourierTimeMs += timer.mark();
            }

            // Wavelet candidate.
            if (!explicitMode || mode == SdfCompressionAlgorithm::Wavelet) {
                ElapsedMs timer;
                SdfGeometryTemplate tmpl;
                tmpl.kind = SdfRepresentationKind::Wavelet;
                tmpl.wavelet = SdfWaveletCompressor::encode(sourceVolume, config);
                if (tmpl.wavelet.valid()) {
                    for (int lvl = 0; lvl <= tmpl.wavelet.levels; ++lvl) {
                        const SdfVolume recon = SdfWaveletCompressor::reconstruct(
                            tmpl.wavelet, lvl);
                        const SdfErrorBounds err = evaluateCandidate(recon);
                        SdfTemplateLod lod;
                        lod.level = static_cast<uint32_t>(lvl);
                        lod.kind = SdfRepresentationKind::Wavelet;
                        const int minTransform = tmpl.wavelet.levels - lvl;
                        const uint32_t begin = tmpl.wavelet.levelOffsets.empty() ? 0u :
                            tmpl.wavelet.levelOffsets[static_cast<size_t>(
                                std::clamp(minTransform, 0, tmpl.wavelet.levels))];
                        const uint32_t count = static_cast<uint32_t>(
                            tmpl.wavelet.positions.size()) - begin;
                        lod.memoryBytes = 16u + tmpl.wavelet.levelOffsets.size() * sizeof(uint32_t) +
                                          begin * sizeof(float) + count * (sizeof(uint32_t) + sizeof(float));
                        lod.maxSdfError = err.maxSdfError;
                        lod.rmsSdfError = err.rmsSdfError;
                        lod.surfaceErrorEstimate = err.surfaceDisplacement;
                        lod.normalDeviationDegrees = err.normalDeviationDegrees;
                        lod.gpuEvalCost = 1.6f;
                        lod.residualLayerCount = static_cast<uint32_t>(lvl);
                        tmpl.lods.push_back(lod);
                    }
                    const SdfErrorBounds fullErr = evaluateCandidate(
                        SdfWaveletCompressor::reconstruct(tmpl.wavelet, tmpl.wavelet.levels));
                    tmpl.descriptor = desc;
                    tmpl.geometrySignature = desc.signature;
                    tmpl.structuralHash = desc.signature;
                    tmpl.methodId = static_cast<uint32_t>(SdfCompressionAlgorithm::Wavelet);
                    tmpl.gpuEvalCost = 1.6f;
                    tmpl.errorBounds = fullErr;
                    tmpl.encodedBytes = tmpl.payloadBytes();
                    PendingCandidate pc;
                    pc.candidate.kind = SdfRepresentationKind::Wavelet;
                    pc.candidate.valid = true;
                    pc.candidate.templateBytes = tmpl.payloadBytes();
                    pc.candidate.instanceBytes = instanceBytes;
                    pc.candidate.totalBytes = pc.candidate.templateBytes + instanceBytes;
                    pc.candidate.coefficientBytes = tmpl.wavelet.memoryBytes();
                    pc.candidate.gpuEvalCost = 1.6f;
                    pc.candidate.errorBounds = fullErr;
                    pc.candidate.cpuCostMs = timer.mark();
                    pc.hasNewTemplate = true;
                    pc.tmpl = std::move(tmpl);
                    addPending(std::move(pc));
                }
                timing.waveletTimeMs += timer.mark();
            }

            // Low-rank candidate.
            if (!explicitMode || mode == SdfCompressionAlgorithm::LowRank) {
                ElapsedMs timer;
                SdfGeometryTemplate tmpl;
                tmpl.kind = SdfRepresentationKind::LowRank;
                tmpl.lowRank = SdfLowRankCompressor::encode(sourceVolume, config);
                if (tmpl.lowRank.valid()) {
                    const SdfVolume recon = SdfLowRankCompressor::reconstruct(tmpl.lowRank);
                    const SdfErrorBounds err = evaluateCandidate(recon);
                    tmpl = makeSingleLodTemplate(std::move(tmpl), desc,
                                                 static_cast<uint32_t>(SdfCompressionAlgorithm::LowRank),
                                                 SdfRateDistortionOptimizer::evaluationCost(
                                                     SdfRepresentationKind::LowRank),
                                                 err);
                    PendingCandidate pc;
                    pc.candidate.kind = SdfRepresentationKind::LowRank;
                    pc.candidate.valid = true;
                    pc.candidate.templateBytes = tmpl.payloadBytes();
                    pc.candidate.instanceBytes = instanceBytes;
                    pc.candidate.totalBytes = pc.candidate.templateBytes + instanceBytes;
                    pc.candidate.coefficientBytes = tmpl.lowRank.memoryBytes();
                    pc.candidate.gpuEvalCost = tmpl.gpuEvalCost;
                    pc.candidate.errorBounds = err;
                    pc.candidate.cpuCostMs = timer.mark();
                    pc.hasNewTemplate = true;
                    pc.tmpl = std::move(tmpl);
                    addPending(std::move(pc));
                }
                timing.lowRankTimeMs += timer.mark();
            }

            // 3D Lorenzo predictive lattice candidate.
            if ((!explicitMode || mode == SdfCompressionAlgorithm::Lorenzo) &&
                config.enableLorenzo) {
                ElapsedMs timer;
                SdfGeometryTemplate tmpl;
                tmpl.kind = SdfRepresentationKind::Lorenzo;
                tmpl.lorenzo = SdfLorenzoCompressor::encode(sourceVolume, config);
                if (tmpl.lorenzo.valid()) {
                    const SdfVolume recon = SdfLorenzoCompressor::reconstruct(tmpl.lorenzo);
                    const SdfErrorBounds err = evaluateCandidate(recon);
                    tmpl = makeSingleLodTemplate(std::move(tmpl), desc,
                                                 static_cast<uint32_t>(SdfCompressionAlgorithm::Lorenzo),
                                                 SdfRateDistortionOptimizer::evaluationCost(
                                                     SdfRepresentationKind::Lorenzo),
                                                 err);
                    PendingCandidate pc;
                    pc.candidate.kind = SdfRepresentationKind::Lorenzo;
                    pc.candidate.valid = true;
                    pc.candidate.templateBytes = tmpl.payloadBytes();
                    pc.candidate.instanceBytes = instanceBytes;
                    pc.candidate.totalBytes = pc.candidate.templateBytes + instanceBytes;
                    pc.candidate.coefficientBytes = tmpl.lorenzo.memoryBytes();
                    pc.candidate.gpuEvalCost = tmpl.gpuEvalCost;
                    pc.candidate.errorBounds = err;
                    pc.candidate.cpuCostMs = timer.mark();
                    pc.hasNewTemplate = true;
                    pc.tmpl = std::move(tmpl);
                    addPending(std::move(pc));
                }
                timing.lorenzoTimeMs += timer.mark();
            }

            // Block Floating Point lattice candidate.
            if ((!explicitMode || mode == SdfCompressionAlgorithm::BlockFloat) &&
                config.enableBlockFloat) {
                ElapsedMs timer;
                SdfGeometryTemplate tmpl;
                tmpl.kind = SdfRepresentationKind::BlockFloat;
                tmpl.blockFloat = SdfBlockFloatingPointCompressor::encode(sourceVolume, config);
                if (tmpl.blockFloat.valid()) {
                    const SdfVolume recon =
                        SdfBlockFloatingPointCompressor::reconstruct(tmpl.blockFloat);
                    const SdfErrorBounds err = evaluateCandidate(recon);
                    tmpl = makeSingleLodTemplate(std::move(tmpl), desc,
                                                 static_cast<uint32_t>(SdfCompressionAlgorithm::BlockFloat),
                                                 SdfRateDistortionOptimizer::evaluationCost(
                                                     SdfRepresentationKind::BlockFloat),
                                                 err);
                    PendingCandidate pc;
                    pc.candidate.kind = SdfRepresentationKind::BlockFloat;
                    pc.candidate.valid = true;
                    pc.candidate.templateBytes = tmpl.payloadBytes();
                    pc.candidate.instanceBytes = instanceBytes;
                    pc.candidate.totalBytes = pc.candidate.templateBytes + instanceBytes;
                    pc.candidate.coefficientBytes = tmpl.blockFloat.memoryBytes();
                    pc.candidate.gpuEvalCost = tmpl.gpuEvalCost;
                    pc.candidate.errorBounds = err;
                    pc.candidate.cpuCostMs = timer.mark();
                    pc.hasNewTemplate = true;
                    pc.tmpl = std::move(tmpl);
                    addPending(std::move(pc));
                }
                timing.blockFloatTimeMs += timer.mark();
            }

            // Adaptive uniform quantization candidate.
            if ((!explicitMode || mode == SdfCompressionAlgorithm::AdaptiveQuant) &&
                config.enableAdaptiveQuant) {
                ElapsedMs timer;
                SdfGeometryTemplate tmpl;
                tmpl.kind = SdfRepresentationKind::AdaptiveQuant;
                tmpl.adaptiveQuant =
                    SdfAdaptiveQuantizedCompressor::encode(sourceVolume, config);
                if (tmpl.adaptiveQuant.valid()) {
                    const SdfVolume recon =
                        SdfAdaptiveQuantizedCompressor::reconstruct(tmpl.adaptiveQuant);
                    const SdfErrorBounds err = evaluateCandidate(recon);
                    tmpl = makeSingleLodTemplate(std::move(tmpl), desc,
                                                 static_cast<uint32_t>(SdfCompressionAlgorithm::AdaptiveQuant),
                                                 SdfRateDistortionOptimizer::evaluationCost(
                                                     SdfRepresentationKind::AdaptiveQuant),
                                                 err);
                    PendingCandidate pc;
                    pc.candidate.kind = SdfRepresentationKind::AdaptiveQuant;
                    pc.candidate.valid = true;
                    pc.candidate.templateBytes = tmpl.payloadBytes();
                    pc.candidate.instanceBytes = instanceBytes;
                    pc.candidate.totalBytes = pc.candidate.templateBytes + instanceBytes;
                    pc.candidate.coefficientBytes = tmpl.adaptiveQuant.memoryBytes();
                    pc.candidate.gpuEvalCost = tmpl.gpuEvalCost;
                    pc.candidate.errorBounds = err;
                    pc.candidate.cpuCostMs = timer.mark();
                    pc.hasNewTemplate = true;
                    pc.tmpl = std::move(tmpl);
                    addPending(std::move(pc));
                }
                timing.adaptiveQuantTimeMs += timer.mark();
            }

            // Progressive adaptive SDF candidate (Hybrid experimentation).
            if (!explicitMode) {
                ElapsedMs timer;
                SdfGeometryTemplate tmpl;
                tmpl.kind = SdfRepresentationKind::Progressive;
                int baseRes = 2;
                int levels = std::min(config.lodLevels, 6);
                while (levels > 0 && (baseRes << levels) > n) --levels;
                tmpl.progressive = SdfProgressiveCompressor::encode(
                    sourceVolume, baseRes, levels, config.maxSdfError);
                if (tmpl.progressive.valid()) {
                    for (int lvl = 0; lvl <= tmpl.progressive.levels; ++lvl) {
                        const SdfVolume recon = SdfProgressiveCompressor::reconstruct(
                            tmpl.progressive, lvl);
                        const SdfErrorBounds err = evaluateCandidate(recon);
                        SdfTemplateLod lod;
                        lod.level = static_cast<uint32_t>(lvl);
                        lod.kind = SdfRepresentationKind::Progressive;
                        uint64_t bytes = tmpl.progressive.base.memoryBytes() + 16u;
                        for (const SdfResidualLayer& layer : tmpl.progressive.residualLayers)
                            if (layer.level <= lvl) bytes += layer.memoryBytes();
                        lod.memoryBytes = bytes;
                        lod.maxSdfError = err.maxSdfError;
                        lod.rmsSdfError = err.rmsSdfError;
                        lod.surfaceErrorEstimate = err.surfaceDisplacement;
                        lod.normalDeviationDegrees = err.normalDeviationDegrees;
                        lod.gpuEvalCost = 2.2f;
                        lod.residualLayerCount = static_cast<uint32_t>(lvl);
                        tmpl.lods.push_back(lod);
                    }
                    const SdfErrorBounds fullErr = evaluateCandidate(
                        SdfProgressiveCompressor::reconstruct(tmpl.progressive,
                                                              tmpl.progressive.levels));
                    tmpl.descriptor = desc;
                    tmpl.geometrySignature = desc.signature;
                    tmpl.structuralHash = desc.signature;
                    tmpl.methodId = static_cast<uint32_t>(SdfCompressionAlgorithm::Hybrid);
                    tmpl.gpuEvalCost = 2.2f;
                    tmpl.errorBounds = fullErr;
                    tmpl.encodedBytes = tmpl.payloadBytes();
                    PendingCandidate pc;
                    pc.candidate.kind = SdfRepresentationKind::Progressive;
                    pc.candidate.valid = true;
                    pc.candidate.templateBytes = tmpl.payloadBytes();
                    pc.candidate.instanceBytes = instanceBytes;
                    pc.candidate.totalBytes = pc.candidate.templateBytes + instanceBytes;
                    pc.candidate.coefficientBytes = tmpl.progressive.memoryBytes();
                    pc.candidate.residualBytes = tmpl.progressive.memoryBytes();
                    pc.candidate.gpuEvalCost = 2.2f;
                    pc.candidate.errorBounds = fullErr;
                    pc.candidate.cpuCostMs = timer.mark();
                    pc.hasNewTemplate = true;
                    pc.tmpl = std::move(tmpl);
                    addPending(std::move(pc));
                }
            }

            std::vector<SdfCompressionCandidate> candidateList;
            candidateList.reserve(pending.size());
            for (const PendingCandidate& pc : pending) candidateList.push_back(pc.candidate);
            ElapsedMs optTimer;
            bool rejectedForSavings = false;
            const int selected = SdfRateDistortionOptimizer::select(
                candidateList, config, originalRegionBytes, allowNoSavings,
                &rejectedForSavings);
            timing.optimizationTimeMs += optTimer.mark();
            (void)rejectedForSavings;

            if (selected >= 0 && static_cast<size_t>(selected) < pending.size()) {
                PendingCandidate& pc = pending[static_cast<size_t>(selected)];
                uint32_t templateId = 0u;
                if (pc.reuseSymbol) {
                    const auto it = symbolOutputTemplate.find(pc.symbolId);
                    if (it != symbolOutputTemplate.end()) {
                        templateId = it->second;
                    } else {
                        templateId = doc.addTemplate(pc.tmpl);
                        symbolOutputTemplate[pc.symbolId] = templateId;
                    }
                } else {
                    templateId = doc.addTemplate(pc.tmpl);
                    if (pc.candidate.kind == SdfRepresentationKind::Symbol)
                        symbolOutputTemplate[pc.symbolId] = templateId;
                }
                SdfSpatialInstance inst;
                inst.templateId = templateId;
                inst.position = region.cube.getMin();
                inst.scale = glm::vec3(cubeLength);
                inst.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                inst.brushIndex = region.sourceNode.brushIndex;
                inst.textureType = region.sourceNode.textureType;
                inst.data = region.sourceNode.data;
                inst.hsv = region.sourceNode.hsv;
                inst.hasMaterialOverride = true;
                inst.sourceNode = static_cast<uint32_t>(std::max<int32_t>(0, region.nodeIndex));
                inst.errorBounds = pc.candidate.errorBounds;
                doc.addInstance(inst);
                if (pc.candidate.kind == SdfRepresentationKind::Symbol)
                    dictionary.recordUse(pc.symbolId, pc.candidate.errorBounds.maxSdfError);
                return;
            }

            // Try to split an uncompressed region along source children.
            if (!region.synthetic && source.containsNode(region.nodeIndex) &&
                depth < config.maxCompressionDepth) {
                const SdfSourceNode& node =
                    source.nodes[static_cast<size_t>(region.nodeIndex)];
                bool hasChild = false;
                for (int slot = 0; slot < 8; ++slot)
                    if (node.children[slot] >= 0) { hasChild = true; break; }
                if (hasChild) {
                    for (int slot = 0; slot < 8; ++slot) {
                        RegionSpec childSpec;
                        childSpec.cube = region.cube.getChild(slot);
                        const int32_t childIndex = node.children[slot];
                        childSpec.nodeIndex = childIndex;
                        if (childIndex >= 0 && source.containsNode(childIndex)) {
                            childSpec.sourceNode =
                                source.nodes[static_cast<size_t>(childIndex)];
                            childSpec.synthetic = false;
                        } else {
                            SdfSourceNode syntheticNode = node;
                            for (int i = 0; i < 8; ++i) syntheticNode.children[i] = -1;
                            SDF::getChildSDF(node.sdf, static_cast<unsigned>(slot),
                                             syntheticNode.sdf);
                            syntheticNode.bits =
                                geometryTypeBits(SDF::eval(syntheticNode.sdf));
                            childSpec.sourceNode = syntheticNode;
                            childSpec.synthetic = true;
                        }
                        processRegion(childSpec, depth + 1);
                    }
                    return;
                }
            }

            // Exact original fallback template (local normalized field).
            SdfGeometryTemplate tmpl;
            tmpl.kind = SdfRepresentationKind::Original;
            tmpl.originalSource = buildLocalSourceTree(source, region, cubeLength);
            SdfErrorBounds zero;
            tmpl = makeSingleLodTemplate(std::move(tmpl), desc, 0u, 1.0f, zero);
            const uint32_t tid = doc.addTemplate(std::move(tmpl));
            SdfSpatialInstance inst;
            inst.templateId = tid;
            inst.position = region.cube.getMin();
            inst.scale = glm::vec3(cubeLength);
            inst.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            inst.brushIndex = region.sourceNode.brushIndex;
            inst.textureType = region.sourceNode.textureType;
            inst.data = region.sourceNode.data;
            inst.hsv = region.sourceNode.hsv;
            inst.hasMaterialOverride = true;
            inst.sourceNode = static_cast<uint32_t>(std::max<int32_t>(0, region.nodeIndex));
            doc.addInstance(inst);
        };

    RegionSpec rootRegion;
    rootRegion.nodeIndex = source.rootIndex;
    rootRegion.cube = source.rootCube;
    if (source.containsNode(source.rootIndex))
        rootRegion.sourceNode = source.nodes[static_cast<size_t>(source.rootIndex)];
    processRegion(rootRegion, 0);

    // Hybrid also considers the exact Recursive DAG as a whole-scene candidate.
    if (mode == SdfCompressionAlgorithm::Hybrid) {
        ElapsedMs hashTimer;
        SdfCompressedOctree recursive = SdfRecursiveCompressor::encode(source, config);
        timing.hashingTimeMs += hashTimer.mark();
        const SdfCompressionStats regionStats = summarize(doc);
        if (!recursive.empty() &&
            recursive.stats.compressedBytes < regionStats.compressedBytes) {
            recursive.config = config;
            doc = std::move(recursive);
        }
    }
    const double totalMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - totalStart).count();
    (void)totalTimer;
    finalizeStats(doc, source, config, totalMs, timing);
    return doc;
}

SdfCompressedOctree SdfCompressionEngine::compressRegion(const SdfSourceTree& source,
                                                         int32_t nodeIndex,
                                                         const SdfCompressionConfig& config) {
    if (!source.containsNode(nodeIndex)) return SdfCompressedOctree();
    SdfSourceTree local;
    local.rootCube = source.nodeCubes[static_cast<size_t>(nodeIndex)];
    std::map<int32_t, int32_t> remap;
    std::function<int32_t(int32_t)> copyNode = [&](int32_t oldIndex) -> int32_t {
        if (!source.containsNode(oldIndex)) return -1;
        const auto found = remap.find(oldIndex);
        if (found != remap.end()) return found->second;
        const int32_t newIndex = static_cast<int32_t>(local.nodes.size());
        remap[oldIndex] = newIndex;
        SdfSourceNode node = source.nodes[static_cast<size_t>(oldIndex)];
        for (int i = 0; i < 8; ++i) node.children[i] = -1;
        local.nodes.push_back(node);
        const SdfSourceNode& original = source.nodes[static_cast<size_t>(oldIndex)];
        for (int slot = 0; slot < 8; ++slot) {
            if (original.children[slot] >= 0)
                local.nodes[static_cast<size_t>(newIndex)].children[slot] =
                    copyNode(original.children[slot]);
        }
        return newIndex;
    };
    local.rootIndex = copyNode(nodeIndex);
    local.refreshCubes();
    return compress(local, config);
}
