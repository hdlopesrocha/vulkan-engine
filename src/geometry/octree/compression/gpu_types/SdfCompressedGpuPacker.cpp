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

void appendDense(std::vector<uint32_t>& payload, const SdfVolume& volume,
                 uint32_t& offset, uint32_t& count, uint32_t& resolution) {
    offset = static_cast<uint32_t>(payload.size());
    resolution = static_cast<uint32_t>(volume.valid() ? volume.resolution() : 0u);
    if (!volume.valid()) {
        count = 0u;
        return;
    }
    for (float v : volume.samples()) appendFloat(payload, std::isfinite(v) ? v : 0.0f);
    count = static_cast<uint32_t>(payload.size()) - offset;
}

} // namespace

SdfCompressedGpuTable SdfCompressedGpuPacker::pack(const SdfCompressedOctree& document) {
    SdfCompressedGpuTable table;
    table.header.magic = 0x53434750u;
    table.header.version = 1u;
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
                                0.0f, 0.0f);
        gt.localBounds = glm::vec4(t.localMin, t.localMax.x);
        gt.lodOffset = static_cast<uint32_t>(table.lods.size());
        gt.lodCount = static_cast<uint32_t>(t.lods.size());
        for (const SdfTemplateLod& lod : t.lods) {
            SdfCompressedGpuLod gl;
            gl.level = lod.level;
            gl.kind = static_cast<uint32_t>(lod.kind);
            gl.maxSdfError = lod.maxSdfError;
            gl.rmsSdfError = lod.rmsSdfError;
            gl.surfaceErrorEstimate = lod.surfaceErrorEstimate;
            gl.gpuEvalCost = lod.gpuEvalCost;
            gl.payloadOffsetWords = 0u;
            gl.payloadWordCount = 0u;
            table.lods.push_back(gl);
        }
        if (t.kind == SdfRepresentationKind::Structural) {
            gt.encoding = 1u;
            gt.resolution = 2u;
            gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
            for (int i = 0; i < 8; ++i)
                appendFloat(table.payload, t.structural.sdf[i]);
            for (int i = 0; i < 8; ++i)
                table.payload.push_back(static_cast<uint32_t>(t.structural.children[i]));
            gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                                  gt.payloadOffsetWords;
        } else if (t.kind == SdfRepresentationKind::Fourier && t.fourier.valid()) {
            gt.encoding = 2u;
            gt.resolution = static_cast<uint32_t>(t.fourier.gridResolution);
            gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
            for (size_t i = 0; i < t.fourier.frequencies.size(); ++i) {
                table.payload.push_back(t.fourier.frequencies[i]);
                appendFloat(table.payload, t.fourier.coefficients[i]);
            }
            gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                                  gt.payloadOffsetWords;
        } else if (t.kind == SdfRepresentationKind::LowRank && t.lowRank.valid()) {
            gt.encoding = 3u;
            const uint32_t n = static_cast<uint32_t>(t.lowRank.gridResolution);
            gt.resolution = n;
            gt.payloadOffsetWords = static_cast<uint32_t>(table.payload.size());
            table.payload.push_back(static_cast<uint32_t>(t.lowRank.rank));
            table.payload.push_back(static_cast<uint32_t>(n));
            table.payload.push_back(n * n);
            for (float v : t.lowRank.left) appendFloat(table.payload, v);
            for (float v : t.lowRank.right) appendFloat(table.payload, v);
            gt.payloadWordCount = static_cast<uint32_t>(table.payload.size()) -
                                  gt.payloadOffsetWords;
        } else if (t.kind == SdfRepresentationKind::Symbol && t.canonicalVolume.valid()) {
            gt.encoding = 0u;
            appendDense(table.payload, t.canonicalVolume, gt.payloadOffsetWords,
                        gt.payloadWordCount, gt.resolution);
        } else {
            // Original / Wavelet / Progressive: reconstruct a dense lattice
            // for the experimental GPU evaluator. The CPU document keeps the
            // compact coefficients and remains authoritative.
            gt.encoding = 4u;
            const SdfVolume dense = t.reconstructVolume(8, -1);
            appendDense(table.payload, dense, gt.payloadOffsetWords,
                        gt.payloadWordCount, gt.resolution);
        }
        table.templates.push_back(gt);
    }
    for (const SdfSpatialInstance& inst : document.instances) {
        SdfCompressedGpuInstance gi;
        gi.templateId = inst.templateId;
        gi.lodLevel = inst.lodLevel;
        gi.brushIndex = inst.brushIndex;
        gi.textureType = inst.textureType;
        gi.position = glm::vec4(inst.position, 0.0f);
        gi.scale = glm::vec4(inst.scale, 0.0f);
        gi.rotation = glm::vec4(inst.rotation.w, inst.rotation.x,
                                inst.rotation.y, inst.rotation.z);
        gi.materialData = glm::vec4(inst.data, inst.shapeScale.x, inst.shapeScale.y);
        gi.hsv = glm::vec4(inst.hsv, 0.0f);
        table.instances.push_back(gi);
    }
    table.header.templateCount = static_cast<uint32_t>(table.templates.size());
    table.header.instanceCount = static_cast<uint32_t>(table.instances.size());
    table.header.lodCount = static_cast<uint32_t>(table.lods.size());
    table.header.payloadWordCount = static_cast<uint32_t>(table.payload.size());
    return table;
}
