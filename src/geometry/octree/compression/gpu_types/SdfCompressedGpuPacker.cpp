#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuPacker.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "src/geometry/octree/compression/SdfFourierCompressor.hpp"
#include "src/geometry/octree/compression/SdfGpuRuntimeSelector.hpp"

namespace {

uint32_t floatWord(float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

void appendFloat(std::vector<uint32_t>& words, float value) {
    words.push_back(floatWord(value));
}

void appendUint(std::vector<uint32_t>& words, uint32_t value) {
    words.push_back(value);
}

void appendInt(std::vector<uint32_t>& words, int32_t value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    words.push_back(bits);
}

void appendInt16Pair(std::vector<uint32_t>& words, const std::vector<int16_t>& values) {
    for (size_t i = 0; i < values.size(); i += 2) {
        const uint16_t a = static_cast<uint16_t>(values[i]);
        const uint16_t b = i + 1 < values.size()
            ? static_cast<uint16_t>(values[i + 1]) : 0u;
        words.push_back(static_cast<uint32_t>(a) | (static_cast<uint32_t>(b) << 16u));
    }
}

uint32_t morton3(uint32_t x, uint32_t y, uint32_t z) {
    uint32_t result = 0u;
    for (uint32_t bit = 0u; bit < 10u; ++bit) {
        result |= ((x >> bit) & 1u) << (3u * bit);
        result |= ((y >> bit) & 1u) << (3u * bit + 1u);
        result |= ((z >> bit) & 1u) << (3u * bit + 2u);
    }
    return result;
}

void appendDense(std::vector<uint32_t>& payload, const SdfVolume& volume,
                 uint32_t& offset, uint32_t& count, uint32_t& resolution,
                 bool morton) {
    offset = static_cast<uint32_t>(payload.size());
    resolution = static_cast<uint32_t>(volume.valid() ? volume.resolution() : 0u);
    if (!volume.valid()) {
        count = 0u;
        return;
    }
    if (!morton) {
        for (float v : volume.samples()) appendFloat(payload, v);
    } else {
        const int n = volume.resolution();
        const size_t total = static_cast<size_t>(n) * n * n;
        std::vector<float> reordered(total, 0.0f);
        std::vector<uint8_t> filled(total, 0u);
        for (int z = 0; z < n; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const uint32_t index = morton3(static_cast<uint32_t>(x),
                                                   static_cast<uint32_t>(y),
                                                   static_cast<uint32_t>(z));
                    // Morton code order is not dense for non-power-of-two n;
                    // fall back to linear indexing when the code exceeds the
                    // array, which the shader detects via resolution.
                    if (index < total && !filled[index]) {
                        reordered[index] = volume.at(x, y, z);
                        filled[index] = 1u;
                    } else {
                        // Non-power-of-two dimensions: keep linear order and
                        // clear the morton flag in the caller when required.
                        reordered[static_cast<size_t>((z * n + y) * n + x)] =
                            volume.at(x, y, z);
                    }
                }
        for (float v : reordered) appendFloat(payload, v);
    }
    count = static_cast<uint32_t>(payload.size()) - offset;
}

bool supportsMorton(int resolution) {
    if (resolution < 2) return false;
    return (resolution & (resolution - 1)) == 0;
}

void packOriginalTree(const SdfSourceTree& tree, SdfCompressedGpuTable& table,
                      SdfCompressedGpuTemplate& gt) {
    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::OriginalTree);
    gt.resolution = 0u;
    gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
    appendUint(table.payload, static_cast<uint32_t>(tree.nodes.size()));
    appendUint(table.payload, static_cast<uint32_t>(
        std::max<int32_t>(tree.rootIndex, 0)));
    for (const SdfSourceNode& node : tree.nodes) {
        for (int i = 0; i < 8; ++i) appendFloat(table.payload, node.sdf[i]);
        for (int i = 0; i < 8; ++i) appendInt(table.payload, node.children[i]);
    }
    gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                          gt.payloadOffsetWords;
}

void packStructural(const SdfStructuralNode& node, SdfCompressedGpuTable& table,
                    SdfCompressedGpuTemplate& gt, bool compact) {
    bool compactAllowed = compact;
    if (compactAllowed) {
        for (int32_t c : node.children)
            if (c < 0 ? false : c > 65535) { compactAllowed = false; break; }
    }
    if (!compactAllowed) {
        gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::Structural);
        gt.resolution = 2u;
        gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
        for (int i = 0; i < 8; ++i) appendFloat(table.payload, node.sdf[i]);
        for (int i = 0; i < 8; ++i) appendInt(table.payload, node.children[i]);
        gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                              gt.payloadOffsetWords;
        return;
    }
    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::CompactStructural);
    gt.resolution = 2u;
    gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
    for (int i = 0; i < 8; ++i) appendFloat(table.payload, node.sdf[i]);
    uint32_t mask = 0u;
    std::vector<uint16_t> ids;
    ids.reserve(8);
    for (int slot = 0; slot < 8; ++slot) {
        if (node.children[slot] >= 0) {
            mask |= 1u << static_cast<uint32_t>(slot);
            ids.push_back(static_cast<uint16_t>(node.children[slot]));
        }
    }
    appendUint(table.payload, mask);
    for (size_t i = 0; i < ids.size(); i += 2) {
        const uint32_t a = ids[i];
        const uint32_t b = i + 1 < ids.size() ? ids[i + 1] : 0u;
        appendUint(table.payload, a | (b << 16u));
    }
    gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                          gt.payloadOffsetWords;
}

void packWavelet(const SdfWaveletModel& model, SdfCompressedGpuTable& table,
                 SdfCompressedGpuTemplate& gt) {
    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::Wavelet);
    gt.resolution = static_cast<uint32_t>(model.gridResolution);
    gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
    appendUint(table.payload, static_cast<uint32_t>(model.gridResolution));
    appendUint(table.payload, static_cast<uint32_t>(model.levels));
    appendFloat(table.payload, model.coarse);
    appendUint(table.payload, 0u); // reserved
    for (int l = 0; l < model.levels; ++l) {
        const uint32_t begin = model.levelOffsets.empty() ? 0u :
            model.levelOffsets[static_cast<size_t>(l)];
        const uint32_t end = model.levelOffsets.empty() ? 0u :
            model.levelOffsets[static_cast<size_t>(l + 1)];
        appendUint(table.payload, end - begin);
    }
    for (int l = 0; l < model.levels; ++l) {
        const uint32_t begin = model.levelOffsets[static_cast<size_t>(l)];
        const uint32_t end = model.levelOffsets[static_cast<size_t>(l + 1)];
        for (uint32_t i = begin; i < end; ++i) {
            appendUint(table.payload, model.positions[i]);
            appendFloat(table.payload, model.coefficients[i]);
        }
    }
    gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                          gt.payloadOffsetWords;
}

void packProgressive(const SdfProgressiveModel& model,
                     SdfCompressedGpuTable& table,
                     SdfCompressedGpuTemplate& gt) {
    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::Progressive);
    gt.resolution = static_cast<uint32_t>(model.targetResolution);
    gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
    const uint32_t baseRes = static_cast<uint32_t>(
        model.base.valid() ? model.base.resolution() : 0u);
    appendUint(table.payload, baseRes);
    appendUint(table.payload, static_cast<uint32_t>(model.targetResolution));
    appendUint(table.payload, static_cast<uint32_t>(model.levels));
    appendUint(table.payload, 0u); // reserved
    if (model.base.valid()) {
        for (float v : model.base.samples()) appendFloat(table.payload, v);
    }
    for (const SdfResidualLayer& layer : model.residualLayers) {
        const uint32_t count = static_cast<uint32_t>(layer.indices.size());
        appendUint(table.payload, count);
        appendUint(table.payload, static_cast<uint32_t>(layer.resolution));
        appendFloat(table.payload, layer.quantum);
        appendUint(table.payload, static_cast<uint32_t>(layer.level));
        for (uint32_t idx : layer.indices) appendUint(table.payload, idx);
        const uint32_t valueWords = (count + 1u) / 2u;
        for (uint32_t w = 0u; w < valueWords; ++w) {
            const uint32_t i0 = w * 2u;
            const uint32_t i1 = i0 + 1u;
            const uint16_t v0 = static_cast<uint16_t>(
                layer.values[static_cast<size_t>(i0)]);
            const uint16_t v1 = i1 < count
                ? static_cast<uint16_t>(layer.values[static_cast<size_t>(i1)])
                : static_cast<uint16_t>(0);
            table.payload.push_back(static_cast<uint32_t>(v0) |
                                    (static_cast<uint32_t>(v1) << 16u));
        }
    }
    gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                          gt.payloadOffsetWords;
}

void packLorenzo(const SdfLorenzoModel& model, SdfCompressedGpuTable& table,
                 SdfCompressedGpuTemplate& gt) {
    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::Lorenzo);
    gt.resolution = static_cast<uint32_t>(model.gridResolution);
    gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
    appendFloat(table.payload, model.base);
    appendFloat(table.payload, model.quantum);
    appendUint(table.payload, static_cast<uint32_t>(model.gridResolution));
    appendUint(table.payload, 0u); // reserved
    appendInt16Pair(table.payload, model.residuals);
    gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                          gt.payloadOffsetWords;
}

void packBlockFloat(const SdfBlockFloatingPointModel& model,
                    SdfCompressedGpuTable& table,
                    SdfCompressedGpuTemplate& gt) {
    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::BlockFloat);
    gt.resolution = static_cast<uint32_t>(model.gridResolution);
    gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
    appendUint(table.payload, static_cast<uint32_t>(model.gridResolution));
    appendUint(table.payload, static_cast<uint32_t>(model.blockSize));
    appendUint(table.payload, static_cast<uint32_t>(model.mantissaBits));
    appendUint(table.payload, 0u); // reserved
    for (float scale : model.blockScales) appendFloat(table.payload, scale);
    if (model.mantissaBits == 8) {
        const size_t count = model.mantissa8.size();
        for (size_t i = 0; i < count; i += 4) {
            uint32_t word = 0u;
            for (size_t k = 0; k < 4 && i + k < count; ++k)
                word |= static_cast<uint32_t>(model.mantissa8[i + k]) << (8u * k);
            table.payload.push_back(word);
        }
    } else {
        appendInt16Pair(table.payload, model.mantissa16);
    }
    gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                          gt.payloadOffsetWords;
}

void packAdaptiveQuant(const SdfAdaptiveQuantizedModel& model,
                       SdfCompressedGpuTable& table,
                       SdfCompressedGpuTemplate& gt) {
    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::AdaptiveQuant);
    gt.resolution = static_cast<uint32_t>(model.gridResolution);
    gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
    appendUint(table.payload, static_cast<uint32_t>(model.gridResolution));
    appendUint(table.payload, static_cast<uint32_t>(model.bits));
    appendFloat(table.payload, model.minValue);
    appendFloat(table.payload, model.step);
    for (size_t i = 0; i < model.packed.size(); i += 4) {
        uint32_t word = 0u;
        for (size_t k = 0; k < 4 && i + k < model.packed.size(); ++k)
            word |= static_cast<uint32_t>(model.packed[i + k]) << (8u * k);
        table.payload.push_back(word);
    }
    gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                          gt.payloadOffsetWords;
}

void packLowRank(const SdfLowRankModel& model, SdfCompressedGpuTable& table,
                 SdfCompressedGpuTemplate& gt) {
    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::LowRank);
    const uint32_t n = static_cast<uint32_t>(model.gridResolution);
    gt.resolution = n;
    gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
    appendUint(table.payload, static_cast<uint32_t>(model.rank));
    appendUint(table.payload, n);
    appendUint(table.payload, n * n);
    appendUint(table.payload, static_cast<uint32_t>(std::clamp(model.axis, 0, 2)));
    for (float v : model.left) appendFloat(table.payload, v);
    for (float v : model.right) appendFloat(table.payload, v);
    gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                          gt.payloadOffsetWords;
}

glm::vec4 normalizedQuat(const glm::quat& q) {
    const float len = std::sqrt(q.w * q.w + q.x * q.x +
                                q.y * q.y + q.z * q.z);
    if (!(std::isfinite(len) && len > 1.0e-6f)) {
        return glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
    }
    return glm::vec4(q.w / len, q.x / len, q.y / len, q.z / len);
}

} // namespace

SdfCompressedGpuTable SdfCompressedGpuPacker::pack(
    const SdfCompressedOctree& document) {
    return pack(document, document.config);
}

SdfCompressedGpuTable SdfCompressedGpuPacker::pack(
    const SdfCompressedOctree& document,
    const SdfCompressionConfig& rawConfig) {
    SdfCompressedGpuTable table;
    if (!document.validate()) return table;
    SdfCompressionConfig config = rawConfig;
    config.sanitize();
    table.header.magic = 0x53434750u;
    table.header.version = 2u;
    table.header.errorBounds = glm::vec4(
        document.stats.maxSdfError, document.stats.rmsSdfError,
        document.stats.maxSurfaceDisplacement,
        document.stats.maxNormalDeviationDegrees);

    for (const SdfGeometryTemplate& t : document.templates) {
        SdfCompressedGpuTemplate gt;
        gt.kind = static_cast<uint32_t>(t.kind);
        gt.resolution = static_cast<uint32_t>(t.kind == SdfRepresentationKind::Symbol
                                                  ? t.canonicalVolume.resolution()
                                                  : t.fourier.gridResolution);
        gt.errorBounds = glm::vec4(t.errorBounds.maxSdfError, t.errorBounds.rmsSdfError,
                                   t.errorBounds.surfaceDisplacement,
                                   t.errorBounds.conservativeError);
        gt.evalInfo = glm::vec4(t.gpuEvalCost, std::max(t.errorBounds.lipschitzEstimate, 1.0f),
                                0.0f, (t.kind == SdfRepresentationKind::Structural
                                           ? 1.0f : 0.0f));
        gt.localBounds = glm::vec4(t.localMin.x, t.localMin.y, t.localMin.z, 1.0f);
        gt.extra = glm::vec4(t.localMax.x, t.localMax.y, t.localMax.z, 0.0f);

        const SdfGpuRuntimeDecision decision = SdfGpuRuntimeSelector::decide(t, config);
        const bool predecoded = decision.predecoded &&
            t.kind != SdfRepresentationKind::Structural;
        uint64_t encodingPayloadBytes = t.payloadBytes();
        const uint32_t templatePayloadStart = static_cast<uint32_t>(table.payload.size());

        auto finishDenseFallback = [&](const char* reason) {
            (void)reason;
            gt.encoding = predecoded
                ? static_cast<uint32_t>(SdfCompressedGpuEncoding::PredecodedDense)
                : static_cast<uint32_t>(SdfCompressedGpuEncoding::DecodedDense);
            const int res = predecoded
                ? std::clamp(config.predecodeResolution, 2, 16) : 8;
            const SdfVolume dense = t.reconstructVolume(res, -1);
            const bool morton = config.mortonDenseLayout &&
                                supportsMorton(dense.resolution());
            appendDense(table.payload, dense, gt.payloadOffsetWords,
                        gt.payloadWordCount, gt.resolution, morton);
            if (morton) gt.flags |= 1u;
            if (predecoded) gt.flags |= 2u;
            gt.evalInfo.x = decision.predecodedEvalCost;
        };

        if (predecoded && t.kind != SdfRepresentationKind::Structural) {
            gt.encoding = static_cast<uint32_t>(
                SdfCompressedGpuEncoding::PredecodedDense);
            const int res = std::clamp(config.predecodeResolution, 2, 16);
            const SdfVolume dense = t.reconstructVolume(res, -1);
            const bool morton = config.mortonDenseLayout &&
                                supportsMorton(dense.resolution());
            appendDense(table.payload, dense, gt.payloadOffsetWords,
                        gt.payloadWordCount, gt.resolution, morton);
            if (morton) gt.flags |= 1u;
            gt.flags |= 2u;
            gt.evalInfo.x = decision.predecodedEvalCost;
        } else {
            switch (t.kind) {
                case SdfRepresentationKind::Structural:
                    packStructural(t.structural, table, gt,
                                   config.compactStructuralTopology);
                    break;
                case SdfRepresentationKind::Fourier:
                    if (t.fourier.valid()) {
                        gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::Fourier);
                        gt.resolution = static_cast<uint32_t>(t.fourier.gridResolution);
                        gt.payloadOffsetWords = templatePayloadStart;
                        for (size_t i = 0; i < t.fourier.frequencies.size(); ++i) {
                            appendUint(table.payload, t.fourier.frequencies[i]);
                            appendFloat(table.payload, t.fourier.coefficients[i]);
                        }
                    } else {
                        finishDenseFallback("fourier");
                    }
                    break;
                case SdfRepresentationKind::LowRank:
                    if (t.lowRank.valid()) {
                        packLowRank(t.lowRank, table, gt);
                    } else {
                        finishDenseFallback("lowrank");
                    }
                    break;
                case SdfRepresentationKind::Symbol:
                    if (t.canonicalVolume.valid()) {
                        gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::Dense);
                        const bool morton = config.mortonDenseLayout &&
                                            supportsMorton(t.canonicalVolume.resolution());
                        appendDense(table.payload, t.canonicalVolume, gt.payloadOffsetWords,
                                    gt.payloadWordCount, gt.resolution, morton);
                        if (morton) gt.flags |= 1u;
                    } else {
                        finishDenseFallback("symbol");
                    }
                    break;
                case SdfRepresentationKind::Wavelet:
                    if (t.wavelet.valid()) {
                        packWavelet(t.wavelet, table, gt);
                    } else {
                        finishDenseFallback("wavelet");
                    }
                    break;
                case SdfRepresentationKind::Progressive:
                    if (t.progressive.valid()) {
                        packProgressive(t.progressive, table, gt);
                    } else {
                        finishDenseFallback("progressive");
                    }
                    break;
                case SdfRepresentationKind::Original:
                    if (!t.originalSource.empty()) {
                        packOriginalTree(t.originalSource, table, gt);
                    } else {
                        finishDenseFallback("original");
                    }
                    break;
                case SdfRepresentationKind::Lorenzo:
                    if (t.lorenzo.valid()) {
                        packLorenzo(t.lorenzo, table, gt);
                    } else {
                        finishDenseFallback("lorenzo");
                    }
                    break;
                case SdfRepresentationKind::BlockFloat:
                    if (t.blockFloat.valid()) {
                        packBlockFloat(t.blockFloat, table, gt);
                    } else {
                        finishDenseFallback("blockfloat");
                    }
                    break;
                case SdfRepresentationKind::AdaptiveQuant:
                    if (t.adaptiveQuant.valid()) {
                        packAdaptiveQuant(t.adaptiveQuant, table, gt);
                    } else {
                        finishDenseFallback("adaptivequant");
                    }
                    break;
                default:
                    finishDenseFallback("unknown");
                    break;
            }
        }
        if (gt.payloadWordCount == 0u) {
            gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                                  gt.payloadOffsetWords;
        }
        if (predecoded && gt.encoding == static_cast<uint32_t>(
                SdfCompressedGpuEncoding::PredecodedDense)) {
            encodingPayloadBytes = gt.payloadWordCount * sizeof(uint32_t);
        }
        (void)encodingPayloadBytes;

        gt.lodOffset = static_cast<uint32_t>(table.lods.size());
        const uint32_t encodingId = gt.encoding;
        if (t.lods.empty()) {
            SdfCompressedGpuLod gl;
            gl.level = 0u;
            gl.kind = encodingId;
            gl.payloadOffsetWords = gt.payloadOffsetWords;
            gl.payloadWordCount = gt.payloadWordCount;
            gl.maxSdfError = gt.errorBounds.x;
            gl.rmsSdfError = gt.errorBounds.y;
            gl.surfaceErrorEstimate = gt.errorBounds.z;
            gl.gpuEvalCost = gt.evalInfo.x;
            table.lods.push_back(gl);
        } else {
            for (const SdfTemplateLod& lod : t.lods) {
                SdfCompressedGpuLod gl;
                gl.level = lod.level;
                gl.kind = encodingId;
                gl.payloadOffsetWords = gt.payloadOffsetWords;
                gl.payloadWordCount = gt.payloadWordCount;
                gl.maxSdfError = lod.maxSdfError;
                gl.rmsSdfError = lod.rmsSdfError;
                gl.surfaceErrorEstimate = lod.surfaceErrorEstimate;
                gl.gpuEvalCost = (predecoded || encodingId ==
                    static_cast<uint32_t>(SdfCompressedGpuEncoding::PredecodedDense))
                    ? decision.predecodedEvalCost : lod.gpuEvalCost;
                table.lods.push_back(gl);
            }
        }
        gt.lodCount = static_cast<uint32_t>(table.lods.size()) - gt.lodOffset;
        table.templates.push_back(gt);
    }

    for (const SdfSpatialInstance& inst : document.instances) {
        SdfCompressedGpuInstance gi;
        gi.templateId = inst.templateId;
        gi.lodLevel = inst.lodLevel;
        gi.brushIndex = inst.brushIndex;
        gi.textureType = inst.textureType;
        gi.position = glm::vec4(inst.position,
                                static_cast<float>(inst.sourceNode));
        gi.scale = glm::vec4(inst.scale, inst.hasMaterialOverride ? 1.0f : 0.0f);
        gi.rotation = normalizedQuat(inst.rotation);
        gi.materialData = glm::vec4(inst.data, inst.shapeScale.x, inst.shapeScale.y);
        gi.hsv = glm::vec4(inst.hsv, inst.shapeScale.z);
        table.instances.push_back(gi);
    }
    table.header.templateCount = static_cast<uint32_t>(table.templates.size());
    table.header.instanceCount = static_cast<uint32_t>(table.instances.size());
    table.header.lodCount = static_cast<uint32_t>(table.lods.size());
    table.header.payloadWordCount = static_cast<uint32_t>(table.payload.size());
    table.header.payloadOffsetWords = table.expectedPayloadOffsetWords();
    return table;
}
