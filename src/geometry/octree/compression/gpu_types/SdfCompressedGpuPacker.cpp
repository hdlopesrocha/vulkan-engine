#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuPacker.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "src/geometry/octree/compression/SdfFourierCompressor.hpp"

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

void appendDense(std::vector<uint32_t>& payload, const SdfVolume& volume,
                 uint32_t& offset, uint32_t& count, uint32_t& resolution) {
    offset = static_cast<uint32_t>(payload.size());
    resolution = static_cast<uint32_t>(volume.valid() ? volume.resolution() : 0u);
    if (!volume.valid()) {
        count = 0u;
        return;
    }
    for (float v : volume.samples()) appendFloat(payload, v);
    count = static_cast<uint32_t>(payload.size()) - offset;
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
    // Entries are stored level by level as (position, coefficient) pairs.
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
    SdfCompressedGpuTable table;
    if (!document.validate()) return table;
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

        const uint32_t templatePayloadStart = static_cast<uint32_t>(table.payload.size());
        switch (t.kind) {
            case SdfRepresentationKind::Structural: {
                gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::Structural);
                gt.resolution = 2u;
                gt.payloadOffsetWords = templatePayloadStart;
                for (int i = 0; i < 8; ++i) appendFloat(table.payload, t.structural.sdf[i]);
                for (int i = 0; i < 8; ++i)
                    appendInt(table.payload, t.structural.children[i]);
                break;
            }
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
                    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::DecodedDense);
                    const SdfVolume dense = t.reconstructVolume(8, -1);
                    appendDense(table.payload, dense, gt.payloadOffsetWords,
                                gt.payloadWordCount, gt.resolution);
                }
                break;
            case SdfRepresentationKind::LowRank:
                if (t.lowRank.valid()) {
                    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::LowRank);
                    const uint32_t n = static_cast<uint32_t>(t.lowRank.gridResolution);
                    gt.resolution = n;
                    gt.payloadOffsetWords = templatePayloadStart;
                    appendUint(table.payload, static_cast<uint32_t>(t.lowRank.rank));
                    appendUint(table.payload, n);
                    appendUint(table.payload, n * n);
                    for (float v : t.lowRank.left) appendFloat(table.payload, v);
                    for (float v : t.lowRank.right) appendFloat(table.payload, v);
                } else {
                    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::DecodedDense);
                    const SdfVolume dense = t.reconstructVolume(8, -1);
                    appendDense(table.payload, dense, gt.payloadOffsetWords,
                                gt.payloadWordCount, gt.resolution);
                }
                break;
            case SdfRepresentationKind::Symbol:
                if (t.canonicalVolume.valid()) {
                    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::Dense);
                    appendDense(table.payload, t.canonicalVolume, gt.payloadOffsetWords,
                                gt.payloadWordCount, gt.resolution);
                } else {
                    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::DecodedDense);
                    const SdfVolume dense = t.reconstructVolume(8, -1);
                    appendDense(table.payload, dense, gt.payloadOffsetWords,
                                gt.payloadWordCount, gt.resolution);
                }
                break;
            case SdfRepresentationKind::Wavelet:
                if (t.wavelet.valid()) {
                    packWavelet(t.wavelet, table, gt);
                } else {
                    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::DecodedDense);
                    const SdfVolume dense = t.reconstructVolume(8, -1);
                    appendDense(table.payload, dense, gt.payloadOffsetWords,
                                gt.payloadWordCount, gt.resolution);
                }
                break;
            case SdfRepresentationKind::Progressive:
                if (t.progressive.valid()) {
                    packProgressive(t.progressive, table, gt);
                } else {
                    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::DecodedDense);
                    const SdfVolume dense = t.reconstructVolume(8, -1);
                    appendDense(table.payload, dense, gt.payloadOffsetWords,
                                gt.payloadWordCount, gt.resolution);
                }
                break;
            case SdfRepresentationKind::Original:
                if (!t.originalSource.empty()) {
                    packOriginalTree(t.originalSource, table, gt);
                } else {
                    gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::Dense);
                    appendDense(table.payload, t.canonicalVolume, gt.payloadOffsetWords,
                                gt.payloadWordCount, gt.resolution);
                }
                break;
            default: {
                gt.encoding = static_cast<uint32_t>(SdfCompressedGpuEncoding::DecodedDense);
                const SdfVolume dense = t.reconstructVolume(8, -1);
                appendDense(table.payload, dense, gt.payloadOffsetWords,
                            gt.payloadWordCount, gt.resolution);
                break;
            }
        }
        if (gt.payloadWordCount == 0u && gt.encoding !=
            static_cast<uint32_t>(SdfCompressedGpuEncoding::OriginalTree)) {
            gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                                  gt.payloadOffsetWords;
        }
        if (gt.payloadWordCount == 0u &&
            gt.encoding == static_cast<uint32_t>(SdfCompressedGpuEncoding::OriginalTree)) {
            gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                                  gt.payloadOffsetWords;
        }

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
                gl.gpuEvalCost = lod.gpuEvalCost;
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
